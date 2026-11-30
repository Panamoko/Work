#include "Engine/AI/AllyBehavior.h"
#include "Engine/AI/BTNodes.h"
#include "Engine/AI/AllyServices.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Scene/Entity.h"
#include <cassert>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>    // OutputDebugStringA（木が組めなかったときに理由を出す）
#endif

namespace uel {

    // AI-1 までの AllyComponent の判断（追従・狙う・回復・起こしに行く・撃つ・リロード・向き・地面・アニメ）を、
    // まるごと1つの Task に包んだもの（AI-2）。いつも Running を返すので、木はこの Task をずっと動かし続ける。
    // AI-3〜AI-5 で、中身を Service と Task に少しずつ取り出し、最後（AI-5）にこの Task は消える
    class BTTask_AllyLegacyUpdate : public BTTask {
    public:
        using BTTask::BTTask;
        const char* TypeName() const override { return "AllyLegacyUpdate"; }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override
        {
            (void)mem;
            AllyComponent* ally = ctx.game.self.GetComponent<AllyComponent>();
            if (!ally) return BTStatus::Failure;
            ally->LegacyUpdate(ctx.game);
            return BTStatus::Running;
        }
    };

    namespace {
        std::shared_ptr<const BehaviorTree> BuildAllyTree()
        {
            auto tree = std::make_shared<BehaviorTree>("Ally");

            // Blackboard のキー（並びは表示の順：追う相手 → 狙う敵 → 回復 → 起こす → 戦闘不能）
            Blackboard& bb = tree->BlackboardTemplate();
            bb.AddKey(AllyComponent::kBBLeader, BlackboardKeyType::Entity);
            bb.AddKey(AllyComponent::kBBTarget, BlackboardKeyType::Entity);
            bb.AddKey(AllyComponent::kBBHealTarget, BlackboardKeyType::Entity);
            bb.AddKey(AllyComponent::kBBReviveTarget, BlackboardKeyType::Entity);
            bb.AddKey(AllyComponent::kBBIncapacitated, BlackboardKeyType::Bool);

            // 木（AI-3）。Root に Service を3つ。付けた順に動く（起こす相手 → 狙う敵 → 回復の相手。AI-2 までの Update と同じ順。
            // 回復の相手を選ぶとき、起こしに行く相手が決まっていれば選ばないため、起こす相手が先）。
            // 間隔は AllyComponent::searchInterval の既定の値。AI ごとの値は Service が ScheduleServiceTick で入れ直す
            const float interval = AllyComponent().searchInterval;
            BTSelector& root = tree->SetRoot<BTSelector>("Root");
            root.Serve<BTService_AllyFindReviveTarget>("FindReviveTarget", interval, bb.FindKey(AllyComponent::kBBReviveTarget));
            root.Serve<BTService_AllyFindTarget>("FindTarget", interval, bb.FindKey(AllyComponent::kBBTarget));
            root.Serve<BTService_AllyFindHealTarget>("FindHealTarget", interval,
                bb.FindKey(AllyComponent::kBBHealTarget), bb.FindKey(AllyComponent::kBBReviveTarget));
            root.Add<BTTask_AllyLegacyUpdate>("LegacyUpdate");

            std::string error;
            bool ok = tree->Finalize(&error);
            // Task が「すぐ選び直して」と頼むときに使う番号（AllyServiceSlot）が、付けた順と合っているか
            if (ok && (root.ServiceAt(0).Index() != static_cast<int>(AllyServiceSlot::FindReviveTarget)
                || root.ServiceAt(1).Index() != static_cast<int>(AllyServiceSlot::FindTarget)
                || root.ServiceAt(2).Index() != static_cast<int>(AllyServiceSlot::FindHealTarget))) {
                error = "BehaviorTree 'Ally': AllyServiceSlot does not match the service order";
                ok = false;
            }
            if (!ok) {
#ifdef _WIN32
                OutputDebugStringA(("[BT] " + error + "\n").c_str());
#endif
                assert(false && "Ally behavior tree is invalid");
            }
            return tree;
        }
    }

    std::shared_ptr<const BehaviorTree> GetAllyBehaviorTree()
    {
        static const std::shared_ptr<const BehaviorTree> tree = BuildAllyTree();     // 最初に呼ばれたとき1回だけ作る
        return tree;
    }

} // namespace uel
