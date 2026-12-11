#include "Engine/AI/AllyServices.h"
#include "Engine/AI/AllyQueries.h"
#include "Engine/AI/AllyBehavior.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/HPComponent.h"
#include "Engine/Components/SupportComponent.h"
#include "Engine/Components/LifeStateComponent.h"
#include "Engine/Components/AIPerceptionComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Game/WeaponTrace.h"
#include "Engine/Scene/World.h"
#include <algorithm>

using namespace DirectX;

namespace uel {
    using namespace allyai;

    namespace {
        // Service の最初にすること：AI 仲間の部品を取り、次に動く間隔を AI ごとの設定（searchInterval）にする。
        // 戦闘不能（HP 0。このフレームに倒れた・起き上がったばかりも含む）なら選ばない（AI-2 までと同じく、戦闘不能の間は探さない）
        AllyComponent* BeginAllyService(BTContext& ctx, const BTService& service, TransformComponent*& outT)
        {
            AllyComponent* ally = ctx.game.self.GetComponent<AllyComponent>();
            if (!ally) return nullptr;
            ctx.instance.ScheduleServiceTick(service.Index(), ally->searchInterval);
            outT = ctx.game.self.GetComponent<TransformComponent>();
            const HPComponent* hp = ctx.game.self.GetComponent<HPComponent>();
            const bool down = hp && hp->hp <= 0.0f;
            if (!outT || down) return nullptr;
            return ally;
        }

        // 撃つ位置（目の高さ）。このフレームに動く前の位置（AI-2 までと同じ）
        XMFLOAT3 Muzzle(const AllyComponent& ally, const TransformComponent& t)
        {
            return { t.position.x, t.position.y + ally.aimHeight * t.scale.y, t.position.z };
        }
    }

    // ---- 起こしに行く相手 ----
    void BTService_AllyFindReviveTarget::TickService(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        TransformComponent* t = nullptr;
        AllyComponent* ally = BeginAllyService(ctx, *this, t);
        if (!ally || ally->incapacitated) return;
        Entity& self = ctx.game.self;

        // 今の相手をまだ続けられるなら、何もしない（AI-2 までも、相手がいる間は探さなかった）
        const EntityId cur = ctx.blackboard.GetEntity(reviveKey);
        if (cur.IsValid()) {
            Entity* e = ctx.game.world.Get(cur);
            const LifeStateComponent* ls = e ? e->GetComponent<LifeStateComponent>() : nullptr;
            if (ls && ls->IsDowned() && !ls->IsTakenByOther(self.id)) return;
            // 続けられない（起き上がった・ほかの人が起こし始めた・消えた）：Task と同じ後片付けをして、すぐ次の相手を探す
            ctx.blackboard.SetEntity(reviveKey, EntityId{});
            ally->following = false;
            ally->path.clear();
            // 起こしに行く間は止めていた回復を、このフレームのうちに探す（回復の Service はこの後に動く）
            ally->RequestSearch(AllySearch::Heal);
        }

        Entity* found = FindDownedToRevive(ctx.game, self, t->position, kReviveSearchRange);
        LifeStateComponent* fl = found ? found->GetComponent<LifeStateComponent>() : nullptr;
        if (fl && fl->ReserveRevive(self.id)) {
            ctx.blackboard.SetEntity(reviveKey, found->id);
            ally->following = true;             // すぐ向かう（経路もすぐ作り直す）
            ally->repathTimer = 0.0f;
            ally->path.clear();
            // 起こしに行く間は回復しない。回復の Service（この後に動く）に、このフレームのうちに今の回復をやめてもらう（AI-4。
            // AI-2 までも、起こす相手が決まったフレームに回復をやめていた）
            ally->RequestSearch(AllySearch::Heal);
        }
    }

    // ---- 狙う敵 ----
    void BTService_AllyFindTarget::TickService(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        TransformComponent* t = nullptr;
        AllyComponent* ally = BeginAllyService(ctx, *this, t);
        if (!ally || ally->incapacitated) return;
        Entity& self = ctx.game.self;
        const XMFLOAT3 muzzle = Muzzle(*ally, *t);

        // 知っている敵だけを狙う（AI-8c）。usePerception が false、または部品が無ければ、AI-8b までと同じに射程の中のすべての敵から選ぶ
        const AIPerceptionComponent* perception = ally->usePerception ? self.GetComponent<AIPerceptionComponent>() : nullptr;

        // 今の敵（倒れた・消えた敵は「いない」）。射程の外へ出ていたら外す。忘れた敵（見えないまま maxAge 秒）も外す（AI-8c）
        Entity* target = ctx.game.world.Get(ctx.blackboard.GetEntity(targetKey));
        if (target && !IsTargetable(self, *target)) target = nullptr;
        if (target && perception && !perception->Find(target->id)) target = nullptr;
        float curDist = 1e9f;
        if (target) {
            if (auto* ct = target->GetComponent<TransformComponent>()) curDist = DistXZ(ct->position, t->position);
            if (curDist > ally->attackRange) target = nullptr;
        }

        // いちばん近い敵。今の敵より kRetargetMargin 以上近いときだけ乗り換える。乗り換える前に、見えるかを1回だけ調べる。
        // 見えなければ乗り換えず、その敵を kBlockedMemory 秒は候補から外す（壁の向こうの近い敵と、見えている遠い敵の間で迷わない）
        float foundDist = 0.0f;
        Entity* found = perception
            ? FindNearestKnownEnemy(ctx.game, self, *perception, t->position, ally->attackRange, ally->blockedId, foundDist)
            : FindNearestEnemy(ctx.game, self, t->position, ally->attackRange, ally->blockedId, foundDist);
        if (found && found != target && (!target || foundDist < curDist - kRetargetMargin)) {
            XMFLOAT3 dir; float len;
            if (CanSee(ctx.game, *found, muzzle, dir, len)) {
                target = found;
                ally->attackTimer = (std::max)(ally->attackTimer, ally->reactionTime);     // 新しい敵に構え直す時間
            }
            else {
                ally->blockedId = found->id;
                ally->blockedTimer = kBlockedMemory;
            }
        }
        ctx.blackboard.SetEntity(targetKey, target ? target->id : EntityId{});
    }


    // ---- 回復する相手 ----
    void BTService_AllyFindHealTarget::TickService(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        TransformComponent* t = nullptr;
        AllyComponent* ally = BeginAllyService(ctx, *this, t);
        if (!ally || ally->incapacitated) return;
        Entity& self = ctx.game.self;
        const SupportComponent* support = self.GetComponent<SupportComponent>();
        if (!support) return;
        // 起こしに行く間は回復しない（蘇生が先）。今回復していれば、やめて攻撃に持ち替える
        // （起こす相手がこのフレームに決まったとき。それより後のフレームは、木より先の確かめ＝RefreshBlackboard がやめさせる）
        const EntityId revive = ctx.blackboard.GetEntity(reviveKey);
        if (revive.IsValid() && ctx.game.world.Get(revive)) {
            if (ctx.blackboard.GetEntity(healKey).IsValid()) {
                ctx.blackboard.SetEntity(healKey, EntityId{});
                ally->attackTimer = (std::max)(ally->attackTimer, ally->reactionTime);
            }
            return;
        }
        const XMFLOAT3 muzzle = Muzzle(*ally, *t);

        // 今の相手：続けられない（満タン・届かない・戦闘不能）なら外す。線が壁でさえぎられたら外す
        Entity* healTarget = ctx.game.world.Get(ctx.blackboard.GetEntity(healKey));
        if (healTarget && !KeepHealTarget(self, *t, *support, *healTarget)) {
            healTarget = nullptr;
            ally->attackTimer = (std::max)(ally->attackTimer, ally->reactionTime);     // 攻撃に持ち替える時間
        }
        if (healTarget && healTarget != &self) {
            auto* ht = healTarget->GetComponent<TransformComponent>();
            if (!ht || IsLineBlocked(ctx.game, muzzle, AimPoint(*healTarget, *ht))) {
                healTarget = nullptr;
                ally->attackTimer = (std::max)(ally->attackTimer, ally->reactionTime);
            }
        }

        // いちばん HP の割合が低い味方（始める値以下、届く距離）。今の相手より kHealSwitchMargin 以上低いときだけ乗り換える
        Entity* best = nullptr;
        float bestRatio = support->healStartRatio;
        for (const auto& slot : ctx.game.world.Slots()) {
            if (!slot || !IsHealable(self, *slot)) continue;
            const float r = HpRatio(*slot);
            if (r > bestRatio) continue;
            if (slot.get() != &self) {
                auto* ht = slot->GetComponent<TransformComponent>();
                if (!ht || DistXZ(ht->position, t->position) > support->healRange) continue;
            }
            bestRatio = r;
            best = slot.get();
        }
        if (best && best != healTarget && (!healTarget || bestRatio < HpRatio(*healTarget) - kHealSwitchMargin)) {
            bool visible = true;
            if (best != &self) {
                auto* bt = best->GetComponent<TransformComponent>();
                visible = !IsLineBlocked(ctx.game, muzzle, AimPoint(*best, *bt));
            }
            if (visible) healTarget = best;
        }
        ctx.blackboard.SetEntity(healKey, healTarget ? healTarget->id : EntityId{});
    }

} // namespace uel
