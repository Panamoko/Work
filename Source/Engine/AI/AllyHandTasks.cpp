#include "Engine/AI/AllyHandTasks.h"
#include "Engine/AI/AllyQueries.h"
#include "Engine/AI/AllyBehavior.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/HPComponent.h"
#include "Engine/Components/SupportComponent.h"
#include "Engine/Components/LifeStateComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Game/GameFlow.h"
#include "Engine/Game/Weapon.h"
#include "Engine/Scene/World.h"
#include <algorithm>

using namespace DirectX;

namespace uel {
    using namespace allyai;

    namespace {
        // タクティカルリロード（3-5）：狙う敵がいない状態がこの時間（秒）続き、弾の残りが装弾数のこの割合以下なら詰め替える。
        // 少し待つのは、敵を倒して次の敵へ乗り換える一瞬にリロードを始めないため
        constexpr float kTacticalReloadDelay = 1.0f;
        constexpr float kTacticalReloadRatio = 0.25f;

        // 撃つ・回復する位置（目の高さ）。動いた後の位置
        XMFLOAT3 EyePoint(const AllyComponent& ally, const TransformComponent& t)
        {
            return { t.position.x, t.position.y + ally.aimHeight * t.scale.y, t.position.z };
        }
    }

    // ---- 起こす ----
    BTStatus BTTask_AllyRevive::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        Entity& self = ctx.game.self;
        AllyComponent* ally = self.GetComponent<AllyComponent>();
        auto* t = self.GetComponent<TransformComponent>();
        Entity* reviveE = ctx.game.world.Get(ctx.blackboard.GetEntity(reviveKey));
        LifeStateComponent* life = reviveE ? reviveE->GetComponent<LifeStateComponent>() : nullptr;
        auto* rt = reviveE ? reviveE->GetComponent<TransformComponent>() : nullptr;
        if (!ally || !t || !life || !rt) return BTStatus::Failure;
        // 着いて止まってから（駆け寄っている間は Failure ＝下の子へ進んで、撃つ）
        if (ally->following || DistXZ(rt->position, t->position) > kReviveRange) return BTStatus::Failure;

        life->AddReviveProgress(self.id, ctx.dt);
        ally->revivingThisFrame = true;
        if (ally->attackTimer < ally->reactionTime) ally->attackTimer = ally->reactionTime;     // 起こし終わってから撃つまでの、持ち替えの時間
        return BTStatus::Success;
    }

    // ---- 回復 ----
    BTStatus BTTask_AllyHeal::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        Entity& self = ctx.game.self;
        AllyComponent* ally = self.GetComponent<AllyComponent>();
        auto* t = self.GetComponent<TransformComponent>();
        const SupportComponent* support = self.GetComponent<SupportComponent>();
        Entity* healTarget = ctx.game.world.Get(ctx.blackboard.GetEntity(healKey));
        if (!ally || !t || !support || !healTarget) return BTStatus::Failure;

        if (auto* hhp = healTarget->GetComponent<HPComponent>()) {
            const float before = hhp->hp;
            hhp->hp = (std::min)(hhp->maxHp, hhp->hp + support->healPerSecond * ctx.dt);
            if (ctx.game.flow && ctx.game.flow->stats.active && hhp->hp > before)          // チームの成績：実際に増えた HP（5-5b）
                ctx.game.flow->stats.ForRole(support->GetRole()).healing += hhp->hp - before;
        }
        // 回復の線の両端（HUD で描く。2-3b）
        ally->healingThisFrame = true;
        ally->healFrom = EyePoint(*ally, *t);
        auto* ht = (healTarget != &self) ? healTarget->GetComponent<TransformComponent>() : nullptr;
        if (ht) ally->healTo = AimPoint(*healTarget, *ht);
        else    ally->healTo = AimPoint(self, *t);                                                // 自分を回復：自分の胴体
        if (ally->attackTimer < ally->reactionTime) ally->attackTimer = ally->reactionTime;     // 回復が終わってから撃つまでの、持ち替えの時間
        return BTStatus::Success;
    }

    // ---- 撃つ ----
    BTStatus BTTask_AllyShoot::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        Entity& self = ctx.game.self;
        AllyComponent* ally = self.GetComponent<AllyComponent>();
        auto* t = self.GetComponent<TransformComponent>();
        Entity* target = ctx.game.world.Get(ctx.blackboard.GetEntity(targetKey));
        auto* tt = target ? target->GetComponent<TransformComponent>() : nullptr;
        if (!ally || !t || !tt) return BTStatus::Failure;

        // 撃てるのは、AI の側の時間（attackTimer）と武器の側（CanFire：リロード中でない・間隔が過ぎた・弾がある）の両方がそろったとき。
        // だから撃つ間隔は「武器の間隔」と「AI の撃つ間隔の下限」の遅いほうになる（3-5）。まだなら待つ（この枝の仕事はした＝Success）
        WeaponState* state = nullptr;
        const WeaponStats& weapon = ally->CurrentWeapon(self, state);
        if (ally->attackTimer > 0.0f || !CanFire(weapon, *state)) return BTStatus::Success;

        // 撃つ直前に、もう一度敵が見えるかを調べる（選んだ後に壁の陰へ入ったかもしれない）。
        // レイを飛ばすのは「撃つとき」と「乗り換えるとき」だけ（1発につき、見えるかの確認と本番の2本）
        const XMFLOAT3 origin = EyePoint(*ally, *t);
        XMFLOAT3 dir; float len;
        if (CanSee(ctx.game, *target, origin, dir, len)) {
            // 見えている：狙う向きを AI の腕前（aimSpread）でずらしてから、武器で撃つ（武器のずれ・弾の数・ダメージは FireWeapon の中）。
            // 外れることもある。当たり方・ダメージはプレイヤーと同じ関数
            if (ally->rng == 0) ally->rng = ((self.id.index + 1u) * 2654435761u) ^ (self.id.generation * 40503u) ^ 0x9E3779B9u;  // Entity ごとに違う種
            if (ally->rng == 0) ally->rng = 1u;
            const XMFLOAT3 aimDir = SpreadDirection(dir, ally->aimSpread, ally->rng);
            const WeaponFireResult fire = FireWeapon(ctx.game, weapon, *state, origin, aimDir);
            if (fire.fired) {
                ally->shotFrom = origin;
                ally->shotTo = fire.end;              // 最初の弾が止まった所（外れたら武器の射程の先）
                ally->shotTime = 0.08f;
                ally->attackTimer = ally->attackInterval;   // AI の撃つ間隔の下限
                ally->firedThisFrame = true;
            }
        }
        else {
            // 見えない：この敵はしばらく候補から外して、次のフレームで選び直す
            ally->blockedId = target->id;
            ally->blockedTimer = kBlockedMemory;
            ctx.blackboard.SetEntity(targetKey, EntityId{});
            ally->RequestSearch(AllySearch::Target);
        }
        return BTStatus::Success;
    }

    // ---- リロード（AI-9c）----
    BTStatus BTTask_AllyReload::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        Entity& self = ctx.game.self;
        AllyComponent* ally = self.GetComponent<AllyComponent>();
        if (!ally) return BTStatus::Failure;
        WeaponState* state = nullptr;
        const WeaponStats& weapon = ally->CurrentWeapon(self, state);
        // StartReload は、始めたときだけ true（リロード中・満タンなら false ＝次の子へ）
        return StartReload(weapon, *state) ? BTStatus::Success : BTStatus::Failure;
    }

    // ---- 毎フレームの手の準備 ----
    void BTService_AllyWeaponUpkeep::TickService(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        Entity& self = ctx.game.self;
        AllyComponent* ally = self.GetComponent<AllyComponent>();
        if (!ally) return;
        Entity* target = ctx.game.world.Get(ctx.blackboard.GetEntity(targetKey));
        ally->TickAttackTimers(ctx.dt, target != nullptr);      // 弾の線の残り時間・撃つまでの時間・敵のいない時間

        // 武器（3-5）：ロールの武器の時間を進める（リロード・連射の間隔。プレイヤーと同じ関数）
        WeaponState* state = nullptr;
        const WeaponStats& weapon = ally->CurrentWeapon(self, state);
        UpdateWeapon(weapon, *state, ctx.dt);

        // タクティカルリロード：狙う敵がいない状態が kTacticalReloadDelay 秒続き、弾が装弾数の 1/4 以下なら、次の戦いの前に詰め替える
        if (tacticalReload && ally->idleTime >= kTacticalReloadDelay && state->ammo >= 0
            && state->ammo <= static_cast<int>(weapon.magazineSize * kTacticalReloadRatio))
            StartReload(weapon, *state);       // リロード中・満タンなら何もしない

        // 点数の材料を Blackboard に書く（AI-9c）。武器の時間を進めた後なので、詰め替え終わったフレームから満タンで見える
        if (!writeKeys) return;
        const float ammoRatio = (weapon.magazineSize > 0)
            ? static_cast<float>(state->ammo) / static_cast<float>(weapon.magazineSize) : 1.0f;
        ctx.blackboard.SetFloat(ammoKey, ammoRatio);

        // UtilityScore の DistanceToKey は、相手がいないと「材料が取れない ＝ 0 点」になる。
        // 敵がいないときこそ詰め替えたいので、ここでは「とても遠い」という数にして書く
        float distance = kNoEnemyDistance;
        const auto* t = self.GetComponent<TransformComponent>();
        const auto* tt = target ? target->GetComponent<TransformComponent>() : nullptr;
        if (t && tt) {
            const XMVECTOR d = XMVectorSubtract(XMLoadFloat3(&tt->position), XMLoadFloat3(&t->position));
            distance = XMVectorGetX(XMVector3Length(d));
        }
        ctx.blackboard.SetFloat(enemyDistanceKey, distance);
    }


} // namespace uel
