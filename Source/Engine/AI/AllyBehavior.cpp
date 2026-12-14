#include "Engine/AI/AllyBehavior.h"
#include "Engine/AI/BTNodes.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/AI/AllyServices.h"
#include "Engine/AI/AllyTasks.h"
#include "Engine/AI/AllyHandTasks.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Serialization/BehaviorTreeSerializer.h"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>    // OutputDebugStringA（木を読めなかったときに理由を出す）
#endif

namespace uel {

    namespace {
        void Log(const std::string& text)
        {
#ifdef _WIN32
            OutputDebugStringA(("[BT] " + text + "\n").c_str());
#else
            (void)text;
#endif
        }

        // AllyComponent が使う Blackboard のキー（名前と型）。ファイルの木にも、この5つが要る
        struct RequiredKey { const char* name; BlackboardKeyType type; };
        const RequiredKey kRequiredKeys[] = {
            { AllyComponent::kBBLeader, BlackboardKeyType::Entity },
            { AllyComponent::kBBTarget, BlackboardKeyType::Entity },
            { AllyComponent::kBBHealTarget, BlackboardKeyType::Entity },
            { AllyComponent::kBBReviveTarget, BlackboardKeyType::Entity },
            { AllyComponent::kBBIncapacitated, BlackboardKeyType::Bool },
        };
    }

    void RegisterAllyBTNodes(BTNodeRegistry& registry)
    {
        registry.RegisterService<BTService_AllyFindReviveTarget>(u8"起こしに行く相手を選んで予約する");
        registry.RegisterService<BTService_AllyFindTarget>(u8"狙う敵を選ぶ");
        registry.RegisterService<BTService_AllyFindHealTarget>(u8"回復する相手を選ぶ（Support）");
        registry.RegisterService<BTService_AllyWeaponUpkeep>(u8"毎フレーム：撃つまでの時間・武器・タクティカルリロード");
        registry.RegisterNode<BTTask_AllyMoveToRevive>(u8"起こす相手へ駆け寄る");
        registry.RegisterNode<BTTask_AllyFollow>(u8"プレイヤーについて行く");
        registry.RegisterNode<BTTask_AllyRevive>(u8"着いていれば起こす");
        registry.RegisterNode<BTTask_AllyHeal>(u8"回復の線をつなぐ");
        registry.RegisterNode<BTTask_AllyShoot>(u8"見えていれば撃つ");
        registry.RegisterNode<BTTask_AllyReload>(u8"リロードを始める（いつ始めるかは点数で決める）");
    }

    std::shared_ptr<BehaviorTree> BuildDefaultAllyTree()
    {
        auto tree = std::make_shared<BehaviorTree>(kAllyBehaviorTreeName);

        // Blackboard のキー（並びは表示の順：追う相手 → 狙う敵 → 回復 → 起こす → 戦闘不能）
        Blackboard& bb = tree->BlackboardTemplate();
        for (const RequiredKey& k : kRequiredKeys) bb.AddKey(k.name, k.type);
        const BlackboardKey kLeader = bb.FindKey(AllyComponent::kBBLeader);
        const BlackboardKey kTarget = bb.FindKey(AllyComponent::kBBTarget);
        const BlackboardKey kHeal = bb.FindKey(AllyComponent::kBBHealTarget);
        const BlackboardKey kRevive = bb.FindKey(AllyComponent::kBBReviveTarget);

        // 木（AI-5）。根は SimpleParallel：メイン＝動く、後ろ＝手（起こす・回復・撃つ）。
        // 動きながら撃つ（起こしに駆け寄る間も撃つ）ので、動く枝と手の枝を並べて動かす。メインが先に動くので、動いた後の位置から撃つ。
        //
        // Root に Service を3つ。付けた順に動く（起こす相手 → 狙う敵 → 回復の相手。AI-2 までの Update と同じ順。
        // 回復の相手を選ぶとき、起こしに行く相手が決まっていれば選ばないため、起こす相手が先）。
        // 間隔は AllyComponent::searchInterval の既定の値。AI ごとの値は Service が ScheduleServiceTick で入れ直す
        const float interval = AllyComponent().searchInterval;
        BTSimpleParallel& root = tree->SetRoot<BTSimpleParallel>("Root");
        root.Serve<BTService_AllyFindReviveTarget>("FindReviveTarget", interval, kRevive);
        root.Serve<BTService_AllyFindTarget>("FindTarget", interval, kTarget);
        root.Serve<BTService_AllyFindHealTarget>("FindHealTarget", interval, kHeal, kRevive);

        // メイン：動く。起こす相手がいれば起こしに行き、いなければついて行く。
        // Decorator の止め方は Both：相手が決まったら、ついて行くのを止めてすぐ起こしに行き（LowerPriority）、
        // 相手がいなくなったら、起こしに行くのを止めてついて行くへ戻る（Self）
        BTSelector& move = root.Add<BTSelector>("Move");
        move.Add<BTTask_AllyMoveToRevive>("GoRevive", kRevive)
            .Decorate<BTDecorator_Blackboard>("ReviveTarget is set", kRevive, BTBlackboardQuery::IsSet, BTAbortMode::Both);
        move.Add<BTTask_AllyFollow>("Follow", kLeader, kTarget, kHeal);

        // 後ろ：手。優先度は 回復 → 起こす → 撃つ（ファイル Data/AI/Ally.bt.json と同じ順。2026-12-01 にユーザーが回復を先に決めた。
        // 起こす相手がいる間は FindHealTarget が HealTarget を空にするので、ふつうは起こすほうが動く）。
        // どの Task も1フレームの仕事をしてすぐ終わるので、Hands は毎フレーム前の子から選び直す（AI/AllyHandTasks の説明）。
        // Decorator は入るときに調べるだけ（止め方 None）。
        // WeaponUpkeep は間隔 0（毎フレーム）：撃つまでの時間・武器の時間・タクティカルリロード（回復・撃つより先に動く）
        BTSelector& hands = root.Add<BTSelector>("Hands");
        hands.Serve<BTService_AllyWeaponUpkeep>("WeaponUpkeep", kTarget);
        hands.Add<BTTask_AllyHeal>("Heal", kHeal)
            .Decorate<BTDecorator_Blackboard>("HealTarget is set", kHeal, BTBlackboardQuery::IsSet);
        hands.Add<BTTask_AllyRevive>("Revive", kRevive)
            .Decorate<BTDecorator_Blackboard>("ReviveTarget is set", kRevive, BTBlackboardQuery::IsSet);
        hands.Add<BTTask_AllyShoot>("Shoot", kTarget)
            .Decorate<BTDecorator_Blackboard>("TargetActor is set", kTarget, BTBlackboardQuery::IsSet);

        std::string error;
        if (!tree->Finalize(&error)) {
            Log(error);
            assert(false && "Ally behavior tree is invalid");
        }
        return tree;
    }

    bool CheckAllyTree(const BehaviorTree& tree, std::string* error)
    {
        const Blackboard& bb = tree.BlackboardTemplate();
        for (const RequiredKey& k : kRequiredKeys) {
            const BlackboardKey key = bb.FindKey(k.name);
            if (!key.IsValid() || bb.KeyType(key.index) != k.type) {
                if (error) *error = std::string("the ally tree needs blackboard key '") + k.name + "' (" + BlackboardKeyTypeName(k.type) + ")";
                return false;
            }
        }
        return true;
    }

    bool UsesAllyNodes(const BehaviorTree& tree)
    {
        auto isAlly = [](const char* type) { return std::strncmp(type, "Ally", 4) == 0; };
        for (int i = 0; i < tree.NodeCount(); ++i) {
            const BTNode& n = tree.NodeAt(i);
            if (isAlly(n.TypeName())) return true;
            for (int s = 0; s < n.ServiceCount(); ++s) if (isAlly(n.ServiceAt(s).TypeName())) return true;
        }
        return false;
    }

    // 読んだ木を、パスごとに覚えておく（AI-7c）。ファイルを保存した時刻も覚え、変わっていれば読み直す
    // （エディタで保存した木を、アプリを起動し直さずに次の Play から使うため。AI-7b-1 までは1回読んだら読み直さなかった）
    std::shared_ptr<const BehaviorTree> GetAllyBehaviorTree(const std::string& nameOrPath)
    {
        struct Cached {
            bool hadFile = false;
            std::filesystem::file_time_type time{};
            std::shared_ptr<const BehaviorTree> tree;
        };
        static std::unordered_map<std::string, Cached> cache;
        static std::shared_ptr<const BehaviorTree> builtIn;     // C++ の既定の木（読めない木の代わり。1つを共用）

        RegisterAllyBTNodes(GetBTNodeRegistry());
        const std::string path = BehaviorTreePathFromName(nameOrPath.empty() ? std::string(kAllyBehaviorTreeName) : nameOrPath);
        std::error_code ec;
        const std::filesystem::file_time_type time = std::filesystem::last_write_time(path, ec);
        const bool hasFile = !ec;
        auto it = cache.find(path);
        if (it != cache.end() && it->second.hadFile == hasFile && (!hasFile || it->second.time == time))
            return it->second.tree;     // 前と同じファイル：読んだ木をそのまま使う

        Cached entry;
        entry.hadFile = hasFile;
        entry.time = time;
        std::string error;
        std::shared_ptr<BehaviorTree> loaded = LoadBehaviorTree(path, &error);
        if (loaded && CheckAllyTree(*loaded, &error)) {
            Log("loaded " + path);
            entry.tree = loaded;
        }
        else {
            // 読めない（ファイルが無い・形がおかしい）：理由を出して、C++ の既定の木を使う（ゲームは止めない）
            Log(error + " -> using the built-in ally tree");
            if (!builtIn) builtIn = BuildDefaultAllyTree();
            entry.tree = builtIn;
        }
        cache[path] = entry;
        return entry.tree;
    }

} // namespace uel
