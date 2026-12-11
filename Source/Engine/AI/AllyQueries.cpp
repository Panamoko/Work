#include "Engine/AI/AllyQueries.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Game/Team.h"
#include "Engine/Game/WeaponTrace.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/HPComponent.h"
#include "Engine/Components/HitboxComponent.h"
#include "Engine/Components/SupportComponent.h"
#include "Engine/Components/LifeStateComponent.h"
#include "Engine/Components/AIPerceptionComponent.h"
#include <cmath>

using namespace DirectX;

namespace uel {
    namespace allyai {

        float DistXZ(const XMFLOAT3& a, const XMFLOAT3& b)
        {
            const float dx = a.x - b.x, dz = a.z - b.z;
            return std::sqrt(dx * dx + dz * dz);
        }

        bool IsTargetable(const Entity& self, const Entity& e)
        {
            if (!IsHostile(self, e)) return false;
            auto* hp = e.GetComponent<HPComponent>();
            return hp && hp->hp > 0.0f;
        }

        Entity* FindNearestEnemy(GameContext& ctx, const Entity& self, const XMFLOAT3& from, float range, EntityId avoid, float& outDist)
        {
            Entity* best = nullptr;
            float bestDist = range;
            for (const auto& slot : ctx.world.Slots()) {
                if (!slot || slot.get() == &self || slot->id == avoid || !IsTargetable(self, *slot)) continue;
                auto* et = slot->GetComponent<TransformComponent>();
                if (!et) continue;
                const float d = DistXZ(et->position, from);
                if (d <= bestDist) { bestDist = d; best = slot.get(); }
            }
            outDist = bestDist;
            return best;
        }

        Entity* FindNearestKnownEnemy(GameContext& ctx, const Entity& self, const AIPerceptionComponent& perception,
            const XMFLOAT3& from, float range, EntityId avoid, float& outDist)
        {
            Entity* best = nullptr;
            float bestDist = range;
            for (const PerceivedActor& p : perception.Known()) {
                Entity* e = ctx.world.Get(p.id);
                if (!e || e == &self || p.id == avoid || !IsTargetable(self, *e)) continue;
                auto* et = e->GetComponent<TransformComponent>();
                if (!et) continue;
                const float d = DistXZ(et->position, from);
                if (d <= bestDist) { bestDist = d; best = e; }
            }
            outDist = bestDist;
            return best;
        }


        XMFLOAT3 AimPoint(const Entity& e, const TransformComponent& et)
        {
            if (auto* hb = e.GetComponent<HitboxComponent>()) {
                const auto ws = hb->GetWorldShapes(et);
                return { (ws.bodyA.x + ws.bodyB.x) * 0.5f, (ws.bodyA.y + ws.bodyB.y) * 0.5f, (ws.bodyA.z + ws.bodyB.z) * 0.5f };
            }
            return { et.position.x, et.position.y + 1.0f, et.position.z };
        }

        bool CanSee(GameContext& ctx, Entity& enemy, const XMFLOAT3& origin, XMFLOAT3& outDir, float& outLen)
        {
            auto* et = enemy.GetComponent<TransformComponent>();
            if (!et) return false;
            const XMFLOAT3 aim = AimPoint(enemy, *et);
            XMFLOAT3 d = { aim.x - origin.x, aim.y - origin.y, aim.z - origin.z };
            const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (len < 1e-4f) return false;
            outDir = { d.x / len, d.y / len, d.z / len };
            outLen = len;
            return TraceShot(ctx, origin, outDir, len + 1.0f).entity == &enemy;
        }

        float HpRatio(const Entity& e)
        {
            auto* hp = e.GetComponent<HPComponent>();
            if (!hp || hp->maxHp <= 0.0f) return -1.0f;
            return hp->hp / hp->maxHp;
        }

        bool IsHealable(const Entity& self, const Entity& e)
        {
            if (&e != &self && !IsFriendly(self, e)) return false;
            return HpRatio(e) > 0.0f;
        }

        bool KeepHealTarget(const Entity& self, const TransformComponent& selfT, const SupportComponent& support, const Entity& target)
        {
            if (!IsHealable(self, target) || HpRatio(target) >= support.healStopRatio) return false;
            if (&target == &self) return true;
            auto* ht = target.GetComponent<TransformComponent>();
            return ht && DistXZ(ht->position, selfT.position) <= support.healRange;
        }

        Entity* FindDownedToRevive(GameContext& ctx, const Entity& self, const XMFLOAT3& from, float range)
        {
            Entity* best = nullptr;
            float bestDist = range;
            for (const auto& slot : ctx.world.Slots()) {
                if (!slot || slot.get() == &self || !IsFriendly(self, *slot)) continue;
                auto* ls = slot->GetComponent<LifeStateComponent>();
                auto* st = slot->GetComponent<TransformComponent>();
                if (!ls || !ls->IsDowned() || ls->IsTakenByOther(self.id) || !st) continue;
                const float d = DistXZ(st->position, from);
                if (d <= bestDist) { bestDist = d; best = slot.get(); }
            }
            return best;
        }

    } // namespace allyai
} // namespace uel
