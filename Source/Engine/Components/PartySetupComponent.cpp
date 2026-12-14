#include "Engine/Components/PartySetupComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Game/GameFlow.h"
#include "Engine/Game/Role.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/PlayerComponent.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Components/TankComponent.h"
#include "Engine/Components/DPSComponent.h"
#include "Engine/Components/SupportComponent.h"
#include "Engine/Components/LifeStateComponent.h"
#include "Engine/Serialization/StageSerializer.h"
#include "Engine/Components/SkinnedMeshComponent.h"
#include "Engine/Components/AnimatorComponent.h"
#include "Engine/Components/ShaderComponent.h"
#include "Engine/Components/WeaponModelComponent.h"
#include "Engine/Components/HitboxComponent.h"

#include <cmath>
#include <string>
#define NOMINMAX
#include <windows.h>    // OutputDebugStringA（VS の「出力」に理由を出す）

namespace uel {
    namespace {

        // その Entity のロールを付け替える（前のロールの Component は外す）
        void SetRole(Entity& e, Role role)
        {
            while (e.GetComponent<RoleComponent>()) e.RemoveComponent<RoleComponent>();
            switch (role) {
            case Role::Tank:    e.AddComponent<TankComponent>();    break;
            case Role::DPS:     e.AddComponent<DPSComponent>();     break;
            case Role::Support: e.AddComponent<SupportComponent>(); break;
            }
        }

        // ダウン・蘇生の状態（段階 4）を付ける。もう付いていれば何もしない
        void EnsureLifeState(Entity& e)
        {
            if (!e.GetComponent<LifeStateComponent>()) e.AddComponent<LifeStateComponent>();
        }

        // ロールごとの見た目の Prefab（見た目-2）。SkinnedMesh・Animator・Shader・WeaponModel・Hitbox だけを持つ「着せ替え用」の Prefab で、
        // そのまま Scene に出すことはない。値はこの表の1か所だけ（武器の表 Game/Weapon.cpp の kRoleWeapons と同じ考え方）
        const char* LookPrefabPath(Role role)
        {
            switch (role) {
            case Role::Tank:    return "Data/Prefabs/Look_Tank.prefab.json";
            case Role::DPS:     return "Data/Prefabs/Look_DPS.prefab.json";
            case Role::Support: return "Data/Prefabs/Look_Support.prefab.json";
            }
            return "";
        }

        // from の Component T を複製して、to の同じ種類の Component と入れ替える（無ければ足す）。
        // from に付いていなければ何もしない（to は今のまま）
        template<class T>
        void CopyComponent(const Entity& from, Entity& to)
        {
            const T* src = from.GetComponent<T>();
            if (!src) return;
            for (auto& c : to.components)
                if (dynamic_cast<T*>(c.get())) { c = src->Clone(); return; }     // 同じ場所に入れるので、Update の順番は変わらない
            to.components.push_back(src->Clone());
        }

        // そのロールの見た目を、Prefab から e に写す。動き・判断・HP の Component には触らない
        void ApplyRoleLook(Entity& e, Role role)
        {
            World temp;         // Prefab をいったん出すための、この関数の中だけの World（終わると消える）
            EntityId id;
            const char* path = LookPrefabPath(role);
            if (!StageSerializer::InstantiatePrefab(temp, path, id)) {
                const std::string msg = std::string("[PartySetup] look prefab not found: ") + path + "\n";
                OutputDebugStringA(msg.c_str());
                return;         // 読めなければ、今までの見た目のまま遊べるようにする
            }
            const Entity* look = temp.Get(id);
            if (!look) return;

            // 一人称かどうかは、Play の始めに Engine がプレイヤーにだけ入れた印。Prefab には無いので、覚えておいて戻す
            const auto* before = e.GetComponent<SkinnedMeshComponent>();
            const bool firstPerson = before && before->firstPerson;

            CopyComponent<SkinnedMeshComponent>(*look, e);
            CopyComponent<AnimatorComponent>(*look, e);
            CopyComponent<ShaderComponent>(*look, e);
            CopyComponent<WeaponModelComponent>(*look, e);
            CopyComponent<HitboxComponent>(*look, e);

            if (auto* sk = e.GetComponent<SkinnedMeshComponent>()) sk->firstPerson = firstPerson;
        }



    } // namespace

    void PartySetupComponent::Update(GameContext& ctx)
    {
        if (done) return;
        done = true;    // 成功しても失敗しても、1回だけ（毎フレーム Prefab を読みに行かない）

        // 1) プレイヤーに、選んだロールと、ダウン・蘇生の状態を付ける
        Entity* player = nullptr;
        for (const auto& slot : ctx.world.Slots())
            if (slot && slot->GetComponent<PlayerComponent>()) { player = slot.get(); break; }
        if (!player) return;    // プレイヤーのいない Scene（Title など）では何もしない
        auto* pt = player->GetComponent<TransformComponent>();
        if (!pt) return;

        const Role playerRole = ctx.flow ? ctx.flow->playerRole : kDefaultRole;
        SetRole(*player, playerRole);
        EnsureLifeState(*player);
        ApplyRoleLook(*player, playerRole);         // 選んだロールの姿にする（見た目-2）
        if (ctx.flow) ctx.flow->stats.Reset();      // チームの成績を 0 から数え直す（5-5b。RETRY で Stage に戻ったときも）

        // 2) 残りの2つのロールの AI 仲間を、プレイヤーの左後ろ・右後ろに出す（ロールと、ダウン・蘇生の状態も付ける）
        const float yaw = pt->rotationEuler.y * 0.01745329f;    // 度 → ラジアン
        const float fx = std::sin(yaw), fz = std::cos(yaw);     // プレイヤーの前
        const float rx = fz, rz = -fx;                          // プレイヤーの右（左手系・Y が上）
        float side = -1.0f;                                     // 1人目は左、2人目は右
        for (int r = 0; r < kRoleCount; ++r) {
            const Role role = (Role)r;
            if (role == playerRole) continue;

            EntityId id;
            if (allyPrefab.empty() || !StageSerializer::InstantiatePrefab(ctx.world, allyPrefab.c_str(), id)) {
                failed = true;
                const std::string msg = "[PartySetup] ally prefab not found: " + allyPrefab + "\n";
                OutputDebugStringA(msg.c_str());
                return;
            }
            Entity* ally = ctx.world.Get(id);
            if (!ally) continue;
            ally->name = std::string("Ally (") + RoleName(role) + ")";
            AllyComponent* allyAI = ally->GetComponent<AllyComponent>();
            if (!allyAI) allyAI = ally->AddComponent<AllyComponent>();   // Prefab に付け忘れていても動くように
            SetRole(*ally, role);
            allyAI->AssignRole(role);       // AI がロールの木を選べるように（AI-7c。木を受け取る最初の Update より前）
            EnsureLifeState(*ally);
            ApplyRoleLook(*ally, role);             // そのロールの姿にする（見た目-2）
            if (auto* at = ally->GetComponent<TransformComponent>()) {
                at->position = { pt->position.x - fx * spawnBack + rx * spawnSide * side,
                                 pt->position.y,
                                 pt->position.z - fz * spawnBack + rz * spawnSide * side };
                at->rotationEuler.y = pt->rotationEuler.y;      // プレイヤーと同じ向き
            }
            side = -side;
        }
    }

} // namespace uel
