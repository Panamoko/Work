#include "Engine/Components/AllyComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Game/GameFlow.h"
#include "Engine/Game/Team.h"
#include "Engine/Game/WeaponTrace.h"
#include "Engine/Game/Weapon.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/MeshRendererComponent.h"
#include "Engine/Components/PlayerComponent.h"
#include "Engine/Components/AnimatorComponent.h"
#include "Engine/Components/HPComponent.h"
#include "Engine/Components/HitboxComponent.h"
#include "Engine/Components/SupportComponent.h"
#include "Engine/Components/RoleComponent.h"
#include "Engine/Components/LifeStateComponent.h"
#include "Engine/Assets/MeshCache.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Physics/GroundQuery.h"
#include "Engine/AI/EngineNavGrid.h"
#include "Engine/AI/AllyBehavior.h"
#include "Engine/AI/AllyQueries.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace uel {
    namespace {

        // 相手を選ぶ・見えるかを調べる関数と、その値（kBlockedMemory など）は AI/AllyQueries に移した（AI-3。Service と共用）
        // タクティカルリロード（3-5）：狙う敵がいない状態がこの時間（秒）続き、弾の残りが装弾数のこの割合以下なら詰め替える。
        // 少し待つのは、敵を倒して次の敵へ乗り換える一瞬にリロードを始めないため
        constexpr float kTacticalReloadDelay = 1.0f;
        constexpr float kTacticalReloadRatio = 0.25f;
        // 蘇生（4-3）：止まる距離、起こせる距離（プレイヤーと同じ 2m）。探す距離は AI/AllyQueries の kReviveSearchRange
        constexpr float kReviveReach = 1.2f;
        constexpr float kReviveRange = 2.0f;

        // 足元の地面の高さ。OpponentComponent と同じ調べ方（表示中の MeshRenderer のメッシュを真下に調べる）。
        // 今の位置より 1.5m 以上高い面は、頭の上の物とみなして無視する。
        bool FindGround(GameContext& ctx, const Entity& self, const XMFLOAT3& p, float& outY)
        {
            bool  found = false;
            float best = -1e9f;
            for (const auto& slot : ctx.world.Slots()) {
                if (!slot || slot.get() == &self) continue;
                auto* gm = slot->GetComponent<MeshRendererComponent>();
                if (!gm || !gm->visible) continue;
                auto* gt = slot->GetComponent<TransformComponent>();
                if (!gt) continue;
                auto mp = gm->assetId.empty() ? ctx.meshCache.GetCube(ctx.device)
                    : ctx.meshCache.GetOrLoad(ctx.device, gm->assetId);
                if (!mp || !mp->IsValid()) continue;
                XMFLOAT4X4 wm = gt->GetWorldMatrix();
                float y;
                if (RaycastGroundColumn(*mp, XMLoadFloat4x4(&wm), p.x, p.z, y, p.y + 1.5f, &gm->noCollisionSubmesh) && y > best) {
                    best = y;
                    found = true;
                }
            }
            if (found) outY = best;
            return found;
        }

        // グラフに、その名前のパラメータがあるときだけ値を書く（無いときに作らない）
        void SetAnimValue(AnimatorComponent* an, const char* name, float value)
        {
            if (!an) return;
            an->params.SetIfExists(name, value);
        }

    } // namespace

    // Blackboard を作る（AI-2）。キーの一覧は木が持つ（AI/AllyBehavior。UE の BlackboardData）。それをコピーして、番号を覚える
    void AllyComponent::InitBlackboard(const BehaviorTree& tree)
    {
        blackboard = tree.BlackboardTemplate();
        bbLeader = blackboard.FindKey(kBBLeader);
        bbTarget = blackboard.FindKey(kBBTarget);
        bbHealTarget = blackboard.FindKey(kBBHealTarget);
        bbReviveTarget = blackboard.FindKey(kBBReviveTarget);
        bbIncapacitated = blackboard.FindKey(kBBIncapacitated);
    }

    // このフレームに決めた結果を Blackboard に写す（AI-1。判断はまだ Update の中。値が変わったときだけ「変わった回数」が増える）
    void AllyComponent::WriteBlackboard()
    {
        blackboard.SetEntity(bbLeader, leader);
        blackboard.SetEntity(bbTarget, targetId);
        blackboard.SetEntity(bbHealTarget, healTargetId);
        blackboard.SetEntity(bbReviveTarget, reviveTargetId);
        blackboard.SetBool(bbIncapacitated, incapacitated);
    }

    // AI-2：判断は Behavior Tree が動かす。ここでは木を1フレーム動かすだけ（UE の BehaviorTreeComponent の TickComponent）。
    // 今の木（AI/AllyBehavior）：Root の Service が相手を選んで Blackboard に書き（AI-3）、Task が下の LegacyUpdate を呼ぶ
    void AllyComponent::Update(GameContext& ctx)
    {
        if (!behavior.HasTree()) {      // 最初の1回だけ（Clone した物は木も Blackboard も複製されるので、もう一度は作らない）
            std::shared_ptr<const BehaviorTree> tree = GetAllyBehaviorTree();
            InitBlackboard(*tree);
            behavior.SetTree(std::move(tree));
        }
        // 見えなかった敵の記憶（blockedId）を古くする。木より先に行う（AI-3）：FindTarget の Service がこのフレームに選ぶとき、
        // 時間切れの敵をもう候補に戻しておくため（AI-2 までも、選ぶ前に数えていた。UE で Perception の記憶が古くなるのも木の外）
        if (blockedTimer > 0.0f) blockedTimer -= ctx.dt;
        if (blockedTimer <= 0.0f) blockedId = EntityId{};
        behavior.Tick(ctx, blackboard, ctx.dt);
    }

    // 「次のフレームにすぐ選び直して」と Service に頼む（AI-3。UE5 の ScheduleNextTick(0)）
    void AllyComponent::RequestSearch(int serviceSlot)
    {
        behavior.ScheduleServiceTick(serviceSlot, 0.0f);
    }

    // AI-1 までの Update の中身から、「相手を選ぶ」を Service（AI/AllyServices）へ抜いた残り（AI-3）。
    // 木の中の Task（BTTask_AllyLegacyUpdate）が毎フレーム呼ぶ。Service はこの Task より先に動く（同じフレームの中で）
    void AllyComponent::LegacyUpdate(GameContext& ctx)
    {
        using namespace allyai;
        Entity& self = ctx.self;
        auto* t = self.GetComponent<TransformComponent>();
        if (!t) return;
        const float dt = ctx.dt;
        AnimatorComponent* an = self.GetComponent<AnimatorComponent>();     // 無くても動く（アニメが変わらないだけ）

        // Service が選んだ相手を、Blackboard から読む（AI-3）。この後の確かめで使えなくなったら消し、最後に Blackboard へ書き戻す
        reviveTargetId = blackboard.GetEntity(bbReviveTarget);
        targetId = blackboard.GetEntity(bbTarget);
        healTargetId = blackboard.GetEntity(bbHealTarget);

        // 0) 戦闘不能：HP が 0 になったら、その場で止まる（追いかけない・向きも変えない・撃たない）。
        //    HP が戻ったら（蘇生）、また動き出す。ダウン・Dead の状態と時間は LifeStateComponent が持つ（段階 4）
        auto* myHp = self.GetComponent<HPComponent>();
        const bool down = (myHp && myHp->hp <= 0.0f);
        if (down != incapacitated) {
            incapacitated = down;
            following = false;
            path.clear();
            targetId = EntityId{};
            healTargetId = EntityId{};
            reviveTargetId = EntityId{};
            // 起き上がったら、次のフレームにすぐ選び直す（戦闘不能の間、Service は選ばない）
            RequestSearch(static_cast<int>(AllyServiceSlot::FindReviveTarget));
            RequestSearch(static_cast<int>(AllyServiceSlot::FindTarget));
            RequestSearch(static_cast<int>(AllyServiceSlot::FindHealTarget));
            SetAnimValue(an, kAnimDead, down ? 1.0f : 0.0f);    // Bool なので、変わったときだけ書けば値が残る（毎フレーム名前で探さない）
        }

        // 1) 追いかける相手。覚えている相手がいなくなったときだけ World を探し直す（毎フレーム全部を調べない）
        Entity* lead = ctx.world.Get(leader);
        if (!lead) {
            for (const auto& slot : ctx.world.Slots()) {
                if (slot && slot.get() != &self && slot->GetComponent<PlayerComponent>()) {
                    lead = slot.get();
                    leader = lead->id;
                    break;
                }
            }
        }
        TransformComponent* lt = lead ? lead->GetComponent<TransformComponent>() : nullptr;

        // 1a) 起こしに行く相手（4-3。AI の Phase 2）。ダウンした味方（プレイヤーも）がいれば、プレイヤーへの追従と回復より先に、
        //     駆け寄って起こす（L4D2 のボットと同じ。ユーザーと決めた）。
        //     選ぶのは Service（FindReviveTarget。向かう前に相手の LifeStateComponent に予約する）。ここでは毎フレーム、
        //     予約を更新し（0.5 秒更新しないと外れる）、まだ起こせるかを確かめる。起き上がった・ほかの人（プレイヤー）が先に
        //     起こし始めた、なら、あきらめて次のフレームにすぐ次の相手を探してもらう
        Entity* reviveE = ctx.world.Get(reviveTargetId);
        LifeStateComponent* reviveLife = reviveE ? reviveE->GetComponent<LifeStateComponent>() : nullptr;
        if (reviveTargetId.IsValid()) {
            const bool keep = !incapacitated && reviveLife && reviveLife->IsDowned()
                && !reviveLife->IsTakenByOther(self.id) && reviveLife->ReserveRevive(self.id);
            if (!keep) {
                reviveE = nullptr;
                reviveLife = nullptr;
                reviveTargetId = EntityId{};
                RequestSearch(static_cast<int>(AllyServiceSlot::FindReviveTarget));     // もう1人ダウンしているかもしれない
                RequestSearch(static_cast<int>(AllyServiceSlot::FindHealTarget));       // 起こしに行く間は止めていた回復を、すぐ探す
                following = false;              // 追従を、今の位置から決め直す
                path.clear();
            }
        }
        TransformComponent* rt = reviveE ? reviveE->GetComponent<TransformComponent>() : nullptr;

        // 1b) 狙う敵。選ぶのは Service（FindTarget。searchInterval ごと。見えない敵は blockedId に覚えて、しばらく選ばない）。
        //     ここでは毎フレーム、今の敵がまだ狙えるかを確かめ、倒れた・消えたら、次のフレームにすぐ選び直してもらう
        Entity* target = ctx.world.Get(targetId);
        if (targetId.IsValid() && (!target || !IsTargetable(self, *target))) {
            target = nullptr;
            targetId = EntityId{};
            RequestSearch(static_cast<int>(AllyServiceSlot::FindTarget));
        }
        TransformComponent* tt = target ? target->GetComponent<TransformComponent>() : nullptr;

        // 1c) 回復する相手（SupportComponent があるときだけ。2-3）。選ぶのは Service（FindHealTarget）。
        //     ここでは毎フレーム、続けてよいかを確かめる（軽い物だけ）：いなくなった・戦闘不能・満タン・届かない・起こしに行く、なら止めて、
        //     次のフレームにすぐ次の相手を探してもらう。線が壁にさえぎられたかは、Service が選び直すときに調べる
        const SupportComponent* support = self.GetComponent<SupportComponent>();
        Entity* healTarget = ctx.world.Get(healTargetId);
        if (healTargetId.IsValid()) {
            const bool keep = support && !incapacitated && !reviveLife && healTarget && KeepHealTarget(self, *t, *support, *healTarget);
            if (!keep) {
                healTarget = nullptr;
                healTargetId = EntityId{};
                RequestSearch(static_cast<int>(AllyServiceSlot::FindHealTarget));
                attackTimer = (std::max)(attackTimer, reactionTime);    // 攻撃に持ち替える時間
            }
        }
        TransformComponent* ht = (healTarget && healTarget != &self) ? healTarget->GetComponent<TransformComponent>() : nullptr;

        const XMFLOAT3 before = t->position;
        float movedSpeed = 0.0f;
        // 向かう相手：起こす相手がいればその人（kReviveReach まで近づく）、いなければプレイヤー（followDistance まで）
        TransformComponent* goalT = rt ? rt : lt;
        const float stopDist = rt ? kReviveReach : followDistance;
        const float goDist = rt ? kReviveReach : resumeDistance;
        if (goalT && !incapacitated) {
            // 2) 動くか止まるか。止まる距離と動き出す距離を分けて、境目で動く・止まるを繰り返さないようにする
            //    （起こす相手は動かないので、同じ距離でよい）
            const float dist = DistXZ(t->position, goalT->position);
            if (following && dist <= stopDist) { following = false; path.clear(); }
            else if (!following && dist > goDist) { following = true; repathTimer = 0.0f; }

            if (following) {
                // 3) 経路：一定の間隔で、しかも相手が少し動いていたときだけ計算し直す（A* を毎フレーム回さない）
                repathTimer -= dt;
                if (ctx.nav && repathTimer <= 0.0f) {
                    repathTimer = repathInterval;
                    if (path.empty() || DistXZ(pathGoal, goalT->position) > 0.5f) {
                        ctx.nav->FindPath(t->position, goalT->position, path);
                        pathGoal = goalT->position;
                        wpIndex = (path.size() > 1) ? 1 : 0;    // 最初の点は自分のいるマスなので飛ばす
                    }
                }

                // 次に向かう点。経路が無い（グリッドの外など）ときは、相手へまっすぐ向かう
                XMFLOAT3 goal = goalT->position;
                if (!path.empty()) {
                    if (wpIndex >= path.size()) wpIndex = path.size() - 1;
                    if (DistXZ(path[wpIndex], t->position) < 0.5f && wpIndex + 1 < path.size()) ++wpIndex;
                    goal = path[wpIndex];
                }

                const float dx = goal.x - t->position.x;
                const float dz = goal.z - t->position.z;
                const float len = std::sqrt(dx * dx + dz * dz);
                if (len > 1e-4f && dt > 0.0f) {
                    const float step = (std::min)(moveSpeed * dt, len);    // 向かう点を通り過ぎない
                    t->position.x += dx / len * step;
                    t->position.z += dz / len * step;
                    t->rotationEuler.y = std::atan2(dx, dz) * 57.2958f;    // 進む向きを向く
                    movedSpeed = step / dt;
                }
            }
            else {
                // 止まっている間は、起こしている味方 → 回復している味方 → 狙っている敵 → 向かう相手、の順に、いる相手のほうを向く
                const XMFLOAT3& face = rt ? rt->position : (ht ? ht->position : (tt ? tt->position : goalT->position));
                const float fx = face.x - t->position.x;
                const float fz = face.z - t->position.z;
                if (fx * fx + fz * fz > 0.01f) t->rotationEuler.y = std::atan2(fx, fz) * 57.2958f;
            }
        }

        // 4) 地面と重力。地面の判定は全部のメッシュの三角形を調べて重いので、
        //    「横に動いたとき」と「空中にいるとき」だけ行う（止まって立っている間は調べない）
        const bool movedXZ = (t->position.x != before.x || t->position.z != before.z);
        if (movedXZ || !grounded) {
            velY -= 15.0f * dt;
            float ny = t->position.y + velY * dt;
            float gy;
            if (FindGround(ctx, self, t->position, gy) && ny <= gy) {
                ny = gy;
                velY = 0.0f;
                grounded = true;
            }
            else {
                grounded = false;
            }
            t->position.y = ny;
        }

        // 5) 回復と攻撃（同時には使わない。回復が先＝回復する相手がいれば撃たない）。
        //    攻撃：撃てる時間になったら、もう一度敵が見えるかを調べ（選んだ後に壁の陰へ入ったかもしれない）、見えていれば撃つ。
        //    見えなければ撃たず、その敵をしばらく候補から外して、次のフレームで選び直す（壁の向こうの敵にこだわらない）。
        //    レイを飛ばすのは「撃つとき」と「乗り換えるとき」だけ（1発につき、見えるかの確認と本番の2本）。
        //    撃てるのは、AI の側の時間（attackTimer）と武器の側（CanFire：リロード中でない・間隔が過ぎた・弾がある）の両方がそろったとき。
        //    だから撃つ間隔は「武器の間隔」と「AI の撃つ間隔の下限」の遅いほうになる（3-5）
        if (shotTime > 0.0f) shotTime -= dt;
        attackTimer -= dt;
        bool fired = false;

        // 武器（3-5）：ロールの Component があればロールの武器（値は表、状態はロールの Component）、無ければ既定の武器。
        // プレイヤーと同じ関数（Game/Weapon）で、時間を進め・撃ち・リロードする
        RoleComponent* role = self.GetComponent<RoleComponent>();
        const WeaponStats& weapon = role ? role->GetWeapon() : DefaultWeapon();
        WeaponState& weaponState = role ? role->weaponState : fallbackWeapon;
        if (!incapacitated) UpdateWeapon(weapon, weaponState, dt);      // 戦闘不能の間は、リロードも進まない

        // タクティカルリロード：狙う敵がいない状態が kTacticalReloadDelay 秒続き、弾が装弾数の 1/4 以下なら、次の戦いの前に詰め替える
        if (target) idleTime = 0.0f;
        else        idleTime += dt;
        if (!incapacitated && idleTime >= kTacticalReloadDelay && weaponState.ammo >= 0
            && weaponState.ammo <= static_cast<int>(weapon.magazineSize * kTacticalReloadRatio))
            StartReload(weapon, weaponState);       // リロード中・満タンなら何もしない

        // 5-0) 蘇生（4-3）：起こす相手に kReviveRange まで近づいたら、起こす（続けている間、毎フレーム進める）。
        //      起こしている間は撃たない・回復しない（手がふさがる）。攻撃されても続ける（ユーザーが選んだ）
        bool revivingNow = false;
        if (reviveLife && rt && !incapacitated && !following && DistXZ(rt->position, t->position) <= kReviveRange) {   // 着いて止まってから
            reviveLife->AddReviveProgress(self.id, dt);
            revivingNow = true;
            if (attackTimer < reactionTime) attackTimer = reactionTime;     // 起こし終わってから撃つまでの、持ち替えの時間
        }

        // 5a) 回復：線でつないでいる間、毎秒 healPerSecond ずつ回復する（満タンを超えない）。回復している間は撃たない
        if (revivingNow) {
            // 起こしている：撃たない・回復しない
        }
        else if (healTarget && support) {
            if (auto* hhp = healTarget->GetComponent<HPComponent>()) {
                const float before = hhp->hp;
                hhp->hp = (std::min)(hhp->maxHp, hhp->hp + support->healPerSecond * dt);
                if (ctx.flow && ctx.flow->stats.active && hhp->hp > before)                // チームの成績：実際に増えた HP（5-5b）
                    ctx.flow->stats.ForRole(support->GetRole()).healing += hhp->hp - before;
            }
            healFrom = { t->position.x, t->position.y + aimHeight * t->scale.y, t->position.z };     // 動いた後の位置
            if (ht) healTo = AimPoint(*healTarget, *ht);
            else    healTo = AimPoint(self, *t);                                                    // 自分を回復：自分の胴体
            if (attackTimer < reactionTime) attackTimer = reactionTime;     // 回復が終わってから撃つまでの、持ち替えの時間
        }
        else if (tt && !incapacitated && attackTimer <= 0.0f && CanFire(weapon, weaponState)) {
            const XMFLOAT3 origin = { t->position.x, t->position.y + aimHeight * t->scale.y, t->position.z };    // 動いた後の位置から撃つ
            XMFLOAT3 dir; float len;
            if (CanSee(ctx, *target, origin, dir, len)) {
                // 見えている：狙う向きを AI の腕前（aimSpread）でずらしてから、武器で撃つ（武器のずれ・弾の数・ダメージは FireWeapon の中）。
                // 外れることもある。当たり方・ダメージはプレイヤーと同じ関数
                if (rng == 0) rng = ((self.id.index + 1u) * 2654435761u) ^ (self.id.generation * 40503u) ^ 0x9E3779B9u;  // Entity ごとに違う種
                if (rng == 0) rng = 1u;
                const XMFLOAT3 aimDir = SpreadDirection(dir, aimSpread, rng);
                const WeaponFireResult fire = FireWeapon(ctx, weapon, weaponState, origin, aimDir);
                if (fire.fired) {
                    shotFrom = origin;
                    shotTo = fire.end;              // 最初の弾が止まった所（外れたら武器の射程の先）
                    shotTime = 0.08f;
                    attackTimer = attackInterval;   // AI の撃つ間隔の下限
                    fired = true;
                }
            }
            else {
                // 見えない：この敵はしばらく候補から外して、次のフレームで選び直す
                blockedId = target->id;
                blockedTimer = kBlockedMemory;
                targetId = EntityId{};
                RequestSearch(static_cast<int>(AllyServiceSlot::FindTarget));
            }
        }

        // HUD に出す武器の値（HUD がロールの Component を探さなくて済むように、ここで覚えておく）
        hudAmmo = weaponState.ammo;
        hudMagazine = weapon.magazineSize;
        hudReloading = weaponState.IsReloading();

        // 6) アニメーションへ：いまの移動の速さ、撃ったこと、回復しているか
        SetAnimValue(an, kAnimSpeed, movedSpeed);
        if (fired) SetAnimValue(an, kAnimAttack, 1.0f);    // Trigger
        const bool healingNow = healTargetId.IsValid();
        if (healingNow != healAnim) {                        // Bool：変わったときだけ書く
            healAnim = healingNow;
            SetAnimValue(an, kAnimHeal, healingNow ? 1.0f : 0.0f);
        }
        reviving = revivingNow;
        if (revivingNow != reviveAnim) {                     // Bool：変わったときだけ書く（グラフに Revive が無ければ何もしない）
            reviveAnim = revivingNow;
            SetAnimValue(an, kAnimRevive, revivingNow ? 1.0f : 0.0f);
        }
        const LifeStateComponent* myLife = self.GetComponent<LifeStateComponent>();
        const bool downedNow = myLife && myLife->IsDowned();
        if (downedNow != downedAnim) {                       // Bool：ダウン中（Dead とは別。4-4）。変わったときだけ書く
            downedAnim = downedNow;
            SetAnimValue(an, kAnimDowned, downedNow ? 1.0f : 0.0f);
        }

        // 7) Blackboard へ：このフレームに決めた結果（AI-1。判断はここまでで終わっている）
        WriteBlackboard();
    }

} // namespace uel
