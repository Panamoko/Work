#include "Engine/AI/AllyTasks.h"
#include "Engine/AI/AllyQueries.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/AIPerceptionComponent.h"
using namespace DirectX;

namespace uel {

    namespace {
        // Blackboard の Entity のキーの相手の Transform（いない・Transform が無いなら nullptr）
        TransformComponent* TransformOf(BTContext& ctx, BlackboardKey key)
        {
            Entity* e = ctx.game.world.Get(ctx.blackboard.GetEntity(key));
            return e ? e->GetComponent<TransformComponent>() : nullptr;
        }
    }

    // ---- 起こしに行く ----
    BTStatus BTTask_AllyMoveToRevive::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        AllyComponent* ally = ctx.game.self.GetComponent<AllyComponent>();
        if (!ally) return BTStatus::Failure;
        TransformComponent* rt = TransformOf(ctx, reviveKey);
        if (!rt) return BTStatus::Failure;                          // 相手がいない（Decorator が先に止めるので、ふつうは来ない）
        ally->MoveAlongPath(ctx.game, rt->position, allyai::kReviveReach, allyai::kReviveReach, rt->position);
        return BTStatus::Running;
    }

    // ---- ついて行く ----
    BTStatus BTTask_AllyFollow::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        (void)mem;
        AllyComponent* ally = ctx.game.self.GetComponent<AllyComponent>();
        if (!ally) return BTStatus::Failure;
        TransformComponent* lt = TransformOf(ctx, leaderKey);
        if (!lt) {                                                  // プレイヤーがいない：動かないで待つ（AI-2 までと同じ）。地面と重力だけかける
            ally->StepLocomotion(ctx.game);
            return BTStatus::Running;
        }

        // 止まっている間に向く相手：回復している味方（自分は除く） → 狙っている敵 → 知っているが見えていない敵の最後の位置（AI-8c）→ プレイヤー
        const Entity* healE = ctx.game.world.Get(ctx.blackboard.GetEntity(healKey));
        TransformComponent* ht = (healE && healE != &ctx.game.self) ? healE->GetComponent<TransformComponent>() : nullptr;
        TransformComponent* tt = TransformOf(ctx, targetKey);
        // 音・攻撃で知った敵（と見失った敵）の方を向くと、目（視野の扇）で見つけ直せて、狙う敵の候補になる
        const PerceivedActor* unseen = nullptr;
        if (ally->usePerception)
            if (const AIPerceptionComponent* pc = ctx.game.self.GetComponent<AIPerceptionComponent>()) unseen = pc->NewestUnseen();
        if (tt && !ally->IsHealing()) ht = nullptr;      // 回復したいが、敵を撃っている（1つ前のフレームに回復していない）：敵を向く（AI-9c）
        const XMFLOAT3& face = ht ? ht->position : tt ? tt->position : unseen ? unseen->lastKnownPos : lt->position;

        ally->MoveAlongPath(ctx.game, lt->position, ally->followDistance, ally->resumeDistance, face);
        return BTStatus::Running;
    }


} // namespace uel
