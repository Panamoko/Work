#include "Engine/Components/AllyComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Game/Weapon.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/MeshRendererComponent.h"
#include "Engine/Components/PlayerComponent.h"
#include "Engine/Components/AnimatorComponent.h"
#include "Engine/Components/HPComponent.h"
#include "Engine/Components/SupportComponent.h"
#include "Engine/Components/RoleComponent.h"
#include "Engine/Components/LifeStateComponent.h"
#include "Engine/Components/AIPerceptionComponent.h"
#include "Engine/Assets/MeshCache.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Physics/GroundQuery.h"
#include "Engine/AI/EngineNavGrid.h"
#include "Engine/AI/AllyBehavior.h"
#include "Engine/AI/AllyQueries.h"
#include "Engine/AI/AllyServices.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace DirectX;

namespace uel {
    namespace {

        // 相手を選ぶ・見えるかを調べる関数と、その値（kBlockedMemory・kReviveRange など）は AI/AllyQueries（AI-3〜AI-5）。
        // タクティカルリロードの値は AI/AllyHandTasks（AI-5）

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

        // 「すぐ選び直して」と頼む Service の、木の中の番号を種類の名前で探す（AI-6。ファイルの木でも順番に頼らない。1回だけ）
        const char* const types[] = { BTService_AllyFindReviveTarget::kType, BTService_AllyFindTarget::kType, BTService_AllyFindHealTarget::kType };
        for (int s = 0; s < static_cast<int>(AllySearch::Count); ++s) {
            searchService[s] = -1;
            for (int i = 0; i < tree.ServiceCount(); ++i)
                if (std::strcmp(tree.ServiceAt(i).TypeName(), types[s]) == 0) { searchService[s] = i; break; }
        }
    }

    // 1フレームの流れ（AI-5）：
    //   1) 木より先に、Blackboard を今の状態に合わせる（RefreshBlackboard。戦闘不能・追う相手・相手がまだ使えるか）
    //   2) 木を1フレーム動かす（UE の BehaviorTreeComponent の TickComponent）：
    //      Root の Service が相手を選ぶ → 動く枝（起こしに行く／ついて行く。地面と重力も）→ 手の枝（起こす／回復／撃つ）。
    //      戦闘不能の間は木を止めて（UE の StopLogic）、地面と重力・時間だけを進める。起き上がったら根からやり直す（RestartLogic）
    //   3) 木の後に、HUD とアニメの値をまとめる（FinishFrame）
    void AllyComponent::Update(GameContext& ctx)
    {
        if (!behavior.HasTree()) {      // 最初の1回だけ（Clone した物は木も Blackboard も複製されるので、もう一度は作らない）
            // 木は、受け持つロールの木か既定の木（AI-7c）。同じファイルの木は AI 全員で共用する
            std::shared_ptr<const BehaviorTree> tree = GetAllyBehaviorTree(TreeName());
            InitBlackboard(*tree);
            behavior.SetTree(std::move(tree));
        }
        auto* t = ctx.self.GetComponent<TransformComponent>();
        if (!t) return;
        frameStartPos = t->position;
        movedSpeed = 0.0f;
        firedThisFrame = false;
        revivingThisFrame = false;
        healingThisFrame = false;
        // 見えなかった敵の記憶（blockedId）を古くする。木より先に行う（AI-3）：FindTarget の Service がこのフレームに選ぶとき、
        // 時間切れの敵をもう候補に戻しておくため（UE で Perception の記憶が古くなるのも木の外）
        if (blockedTimer > 0.0f) blockedTimer -= ctx.dt;

        // 周りを知る（AI-8a。UE の AIPerceptionComponent）。判断（木）より先に行い、このフレームの判断が、このフレームに知ったことを使えるようにする。
        // 部品が無ければ、ここで付ける（UE で AIController が自分の PerceptionComponent を作るのと同じ。値を変えたいときは Prefab に付けて直す）。
        // 目の位置は撃つ位置と同じ高さ（aimHeight）。戦闘不能の間は何も知らない（起き上がったら、すぐ調べ直す）。
        // AI-8a では知るだけで、判断には使わない（使うのは AI-8c）
        AIPerceptionComponent* perception = ctx.self.GetComponent<AIPerceptionComponent>();
        if (!perception) perception = ctx.self.AddComponent<AIPerceptionComponent>();
        if (incapacitated) perception->Forget();
        else perception->Tick(ctx, { t->position.x, t->position.y + aimHeight * t->scale.y, t->position.z }, t->rotationEuler.y);

        if (blockedTimer <= 0.0f) blockedId = EntityId{};
        RefreshBlackboard(ctx);

        if (incapacitated) {
            if (behavior.IsRunning()) behavior.Stop(ctx, blackboard);     // 戦闘不能：木を止める（動かない・撃たない・回復しない）
            StepLocomotion(ctx);                                            // 空中で倒れたら落ちる
            TickAttackTimers(ctx.dt, false);
        }
        else {
            behavior.Tick(ctx, blackboard, ctx.dt);                         // 止めていたら、根から入り直す
        }
        FinishFrame(ctx);
    }

    // 「すぐ選び直して」と Service に頼む（AI-3。UE5 の ScheduleNextTick(0)）。
    // 木より先（RefreshBlackboard）で頼めば、このフレームの Service がすぐ動く（AI-2 までの「探す間隔の残りを 0 にする」と同じ）
    void AllyComponent::RequestSearch(AllySearch search)
    {
        behavior.ScheduleServiceTick(searchService[static_cast<int>(search)], 0.0f);    // -1（木に無い）なら何もしない
    }

    // 木より先に、Blackboard を今の状態に合わせる（AI-4。AI-2 までの Update の 0・1・1a・1b・1c の「確かめる」部分。中身は同じ）。
    // UE では、相手の Actor が消えると Blackboard の値が自動で空になり、木がすぐ反応する。ここでは「消えた」だけでなく
    // 「倒れた・満タンになった・起き上がった」なども、毎フレーム（軽い確かめだけ）調べて空にする
    void AllyComponent::RefreshBlackboard(GameContext& ctx)
    {
        using namespace allyai;
        Entity& self = ctx.self;
        auto* t = self.GetComponent<TransformComponent>();
        AnimatorComponent* an = self.GetComponent<AnimatorComponent>();

        // 0) 戦闘不能：HP が 0 になったら、その場で止まる（追いかけない・向きも変えない・撃たない）。
        //    HP が戻ったら（蘇生）、また動き出す。ダウン・Dead の状態と時間は LifeStateComponent が持つ（段階 4）
        auto* myHp = self.GetComponent<HPComponent>();
        const bool down = (myHp && myHp->hp <= 0.0f);
        if (down != incapacitated) {
            incapacitated = down;
            following = false;
            path.clear();
            blackboard.SetEntity(bbTarget, EntityId{});
            blackboard.SetEntity(bbHealTarget, EntityId{});
            blackboard.SetEntity(bbReviveTarget, EntityId{});
            // 起き上がったら、このフレームのうちに選び直す（木を根から入り直すので、Service はどのみちすぐ動く）
            RequestSearch(AllySearch::Revive);
            RequestSearch(AllySearch::Target);
            RequestSearch(AllySearch::Heal);
            SetAnimValue(an, kAnimDead, down ? 1.0f : 0.0f);    // Bool なので、変わったときだけ書けば値が残る（毎フレーム名前で探さない）
        }
        blackboard.SetBool(bbIncapacitated, incapacitated);

        // 1) 追いかける相手。覚えている相手がいなくなったときだけ World を探し直す（毎フレーム全部を調べない）
        if (!ctx.world.Get(leader)) {
            for (const auto& slot : ctx.world.Slots()) {
                if (slot && slot.get() != &self && slot->GetComponent<PlayerComponent>()) {
                    leader = slot->id;
                    break;
                }
            }
        }
        blackboard.SetEntity(bbLeader, leader);

        // 1a) 起こしに行く相手（4-3）。選ぶのは Service（FindReviveTarget。向かう前に相手の LifeStateComponent に予約する）。
        //     ここでは毎フレーム、予約を更新し（0.5 秒更新しないと外れる）、まだ起こせるかを確かめる。起き上がった・ほかの人（プレイヤー）が
        //     先に起こし始めた、なら、あきらめて次の相手と、起こしに行く間は止めていた回復の相手を、すぐ探してもらう
        Entity* reviveE = ctx.world.Get(blackboard.GetEntity(bbReviveTarget));
        LifeStateComponent* reviveLife = reviveE ? reviveE->GetComponent<LifeStateComponent>() : nullptr;
        if (blackboard.GetEntity(bbReviveTarget).IsValid()) {
            const bool keep = !incapacitated && reviveLife && reviveLife->IsDowned()
                && !reviveLife->IsTakenByOther(self.id) && reviveLife->ReserveRevive(self.id);
            if (!keep) {
                reviveLife = nullptr;
                blackboard.SetEntity(bbReviveTarget, EntityId{});
                RequestSearch(AllySearch::Revive);     // もう1人ダウンしているかもしれない
                RequestSearch(AllySearch::Heal);
                following = false;              // 追従を、今の位置から決め直す
                path.clear();
            }
        }

        // 1b) 狙う敵。倒れた・消えたら、すぐ選び直してもらう
        const EntityId tid = blackboard.GetEntity(bbTarget);
        if (tid.IsValid()) {
            Entity* target = ctx.world.Get(tid);
            if (!target || !IsTargetable(self, *target)) {
                blackboard.SetEntity(bbTarget, EntityId{});
                RequestSearch(AllySearch::Target);
            }
        }

        // 1c) 回復する相手（SupportComponent があるときだけ。2-3）。続けてよいかを確かめる（軽い物だけ）：
        //     いなくなった・戦闘不能・満タン・届かない・起こしに行く、なら止めて、すぐ次の相手を探してもらう。
        //     線が壁にさえぎられたかは、Service が選び直すときに調べる
        const EntityId hid = blackboard.GetEntity(bbHealTarget);
        if (hid.IsValid()) {
            const SupportComponent* support = self.GetComponent<SupportComponent>();
            Entity* healTarget = ctx.world.Get(hid);
            const bool keep = support && t && !incapacitated && healTarget && KeepHealTarget(self, *t, *support, *healTarget);
            if (!keep) {
                blackboard.SetEntity(bbHealTarget, EntityId{});
                RequestSearch(AllySearch::Heal);

            }
        }
    }

    // 経路に沿って goal へ動く（AI-4。UE の PathFollowingComponent。AI-2 までの Update の 2・3 と同じ中身）。
    // 動く Task（AI/AllyTasks）が、どこへ（goal）・どこまで（stopDist / goDist）・止まったらどちらを向くか（face）を決めて呼ぶ。
    // 最後に地面と重力をかける（AI-5。動いた後、手の枝が撃つ前。AI-2 までの 4 と同じ順番）
    void AllyComponent::MoveAlongPath(GameContext& ctx, const XMFLOAT3& goalPos, float stopDist, float goDist, const XMFLOAT3& face)
    {
        using namespace allyai;
        auto* t = ctx.self.GetComponent<TransformComponent>();
        if (!t) return;
        const float dt = ctx.dt;

        // 2) 動くか止まるか。止まる距離と動き出す距離を分けて、境目で動く・止まるを繰り返さないようにする
        //    （起こす相手は動かないので、同じ距離でよい）
        const float dist = DistXZ(t->position, goalPos);
        if (following && dist <= stopDist) { following = false; path.clear(); }
        else if (!following && dist > goDist) { following = true; repathTimer = 0.0f; }

        if (following) {
            // 3) 経路：一定の間隔で、しかも相手が少し動いていたときだけ計算し直す（A* を毎フレーム回さない）
            repathTimer -= dt;
            if (ctx.nav && repathTimer <= 0.0f) {
                repathTimer = repathInterval;
                if (path.empty() || DistXZ(pathGoal, goalPos) > 0.5f) {
                    ctx.nav->FindPath(t->position, goalPos, path);
                    pathGoal = goalPos;
                    wpIndex = (path.size() > 1) ? 1 : 0;    // 最初の点は自分のいるマスなので飛ばす
                }
            }

            // 次に向かう点。経路が無い（グリッドの外など）ときは、相手へまっすぐ向かう
            XMFLOAT3 goal = goalPos;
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
            // 止まっている間は、face のほうを向く（どれを向くかは Task が決める）
            const float fx = face.x - t->position.x;
            const float fz = face.z - t->position.z;
            if (fx * fx + fz * fz > 0.01f) t->rotationEuler.y = std::atan2(fx, fz) * 57.2958f;
        }
        StepLocomotion(ctx);
    }


    // 近づきすぎた味方から離れる（AI-9d。群れの動きの Separation。UE の RVO Avoidance・Detour Crowd に近い役割）。
// 体をぶつけて止めるのではなく、足りない距離の分だけ少しずつ横へずれる（細い道でも詰まりにくい）。動くのは AI だけで、プレイヤーは押さない
    void AllyComponent::SeparateFromFriends(GameContext& ctx)
    {
        using namespace allyai;
        auto* t = ctx.self.GetComponent<TransformComponent>();
        if (!t || ctx.dt <= 0.0f) return;

        // 1) 近い味方ごとに「離れたい向き × 足りない距離」を足し合わせる
        float pushX = 0.0f, pushZ = 0.0f;
        for (const auto& slot : ctx.world.Slots()) {
            if (!slot || slot.get() == &ctx.self) continue;
            // 先に距離で落とす（ほとんどの Entity はここで終わる）
            auto* ot = slot->GetComponent<TransformComponent>();
            if (!ot) continue;
            float dx = t->position.x - ot->position.x;
            float dz = t->position.z - ot->position.z;
            const float distSq = dx * dx + dz * dz;
            if (distSq >= kPersonalSpace * kPersonalSpace) continue;
            if (std::fabs(t->position.y - ot->position.y) > 1.5f) continue;     // 橋の上と下など、高さが違う

            // 離れる相手は、HP の残っている AI 仲間とプレイヤー。ダウンした味方からは離れない（そばで起こすため）
            const bool isPlayer = (slot->GetComponent<PlayerComponent>() != nullptr);
            if (!isPlayer && !slot->GetComponent<AllyComponent>()) continue;
            auto* hp = slot->GetComponent<HPComponent>();
            if (hp && hp->hp <= 0.0f) continue;

            float dist = std::sqrt(distSq);
            if (dist < 1e-3f) {     // 完全に同じ位置：番号の大小で、反対の向きに分かれる
                dx = (ctx.self.id.index < slot->id.index) ? 1.0f : -1.0f;
                dz = 0.0f;
                dist = 1.0f;        // 向き（dx, dz）の長さ
            }
            const float lack = kPersonalSpace - std::sqrt(distSq);      // 足りない距離
            const float share = isPlayer ? 1.0f : 0.5f;                 // AI 同士は半分ずつ。プレイヤーは動かないので、AI が全部よける
            pushX += dx / dist * lack * share;
            pushZ += dz / dist * lack * share;
        }

        const float push = std::sqrt(pushX * pushX + pushZ * pushZ);
        if (push < 0.02f) return;       // 2cm 未満は気にしない（細かく震えないように）

        // 2) 1フレームに動く量には上限を付ける（瞬間移動に見えないように）
        const float step = (std::min)(push, kSeparationSpeed * ctx.dt);
        XMFLOAT3 next = t->position;
        next.x += pushX / push * step;
        next.z += pushZ / push * step;

        // 3) 歩ける所から、歩けない所（崖・海・木・範囲の外）へは出ない
        if (ctx.nav) {
            int cx = 0, cz = 0, nx = 0, nz = 0;
            const bool walkableNow = ctx.nav->WorldToCell(t->position, cx, cz) && !ctx.nav->Blocked(cx, cz);
            const bool walkableNext = ctx.nav->WorldToCell(next, nx, nz) && !ctx.nav->Blocked(nx, nz);
            if (walkableNow && !walkableNext) return;
        }
        t->position = next;
        movedSpeed = (std::max)(movedSpeed, step / ctx.dt);     // 足のアニメを、動いた速さに合わせる
    }



    // 4) 地面と重力（AI-5 で関数にした。中身は AI-2 までの Update の 4 と同じ）。地面の判定は全部のメッシュの三角形を調べて重いので、
    //    「横に動いたとき」と「空中にいるとき」だけ行う（止まって立っている間は調べない）
    void AllyComponent::StepLocomotion(GameContext& ctx)
    {
        auto* t = ctx.self.GetComponent<TransformComponent>();
        if (!t) return;
        const float dt = ctx.dt;
        if (!incapacitated) SeparateFromFriends(ctx);      // 味方と重ならないように離れる（AI-9d。倒れている間は動かない）
        const bool movedXZ = (t->position.x != frameStartPos.x || t->position.z != frameStartPos.z);
        if (movedXZ || !grounded) {
            velY -= 15.0f * dt;
            float ny = t->position.y + velY * dt;
            float gy;
            if (FindGround(ctx, ctx.self, t->position, gy) && ny <= gy) {
                ny = gy;
                velY = 0.0f;
                grounded = true;
            }
            else {
                grounded = false;
            }
            t->position.y = ny;
        }
    }

    // 撃つまでの時間などを進める（AI-5。AI-2 までの Update の 5 の最初と同じ）。木が動いている間は手の枝の Service（WeaponUpkeep）が、
    // 戦闘不能の間は Update が呼ぶ
    void AllyComponent::TickAttackTimers(float dt, bool hasTarget)
    {
        if (shotTime > 0.0f) shotTime -= dt;
        attackTimer -= dt;
        if (hasTarget) idleTime = 0.0f;
        else           idleTime += dt;
    }

    // 今の武器（3-5）：ロールの Component があればロールの武器（値は表、状態はロールの Component）、無ければ既定の武器
    const WeaponStats& AllyComponent::CurrentWeapon(Entity& self, WeaponState*& outState)
    {
        RoleComponent* role = self.GetComponent<RoleComponent>();
        outState = role ? &role->weaponState : &fallbackWeapon;
        return role ? role->GetWeapon() : DefaultWeapon();
    }

    // 木の後にまとめること（AI-5。AI-2 までの Update の 5 の最後・6・7 と同じ）
    void AllyComponent::FinishFrame(GameContext& ctx)
    {
        Entity& self = ctx.self;
        AnimatorComponent* an = self.GetComponent<AnimatorComponent>();     // 無くても動く（アニメが変わらないだけ）

        // HUD に出す武器の値（HUD がロールの Component を探さなくて済むように、ここで覚えておく）
        WeaponState* weaponState = nullptr;
        const WeaponStats& weapon = CurrentWeapon(self, weaponState);
        hudAmmo = weaponState->ammo;
        hudMagazine = weapon.magazineSize;
        hudReloading = weaponState->IsReloading();

        // HUD 用に、このフレームの相手を覚える（Blackboard が元。HUD・表示は Get… で読む）
        targetId = blackboard.GetEntity(bbTarget);
        healTargetId = healingThisFrame ? blackboard.GetEntity(bbHealTarget) : EntityId{};     // 本当に回復したときだけ（HealTarget は「回復したい相手」。AI-9c）
        reviveTargetId = blackboard.GetEntity(bbReviveTarget);
        reviving = revivingThisFrame;

        // アニメーションへ：いまの移動の速さ、撃ったこと、回復しているか、起こしているか、ダウン中か
        SetAnimValue(an, kAnimSpeed, movedSpeed);
        if (firedThisFrame) SetAnimValue(an, kAnimAttack, 1.0f);    // Trigger
        const bool healingNow = healTargetId.IsValid();
        if (healingNow != healAnim) {                        // Bool：変わったときだけ書く
            healAnim = healingNow;
            SetAnimValue(an, kAnimHeal, healingNow ? 1.0f : 0.0f);
        }
        if (reviving != reviveAnim) {                        // Bool：変わったときだけ書く（グラフに Revive が無ければ何もしない）
            reviveAnim = reviving;
            SetAnimValue(an, kAnimRevive, reviving ? 1.0f : 0.0f);
        }
        const LifeStateComponent* myLife = self.GetComponent<LifeStateComponent>();
        const bool downedNow = myLife && myLife->IsDowned();
        if (downedNow != downedAnim) {                       // Bool：ダウン中（Dead とは別。4-4）。変わったときだけ書く
            downedAnim = downedNow;
            SetAnimValue(an, kAnimDowned, downedNow ? 1.0f : 0.0f);
        }
    }

} // namespace uel
