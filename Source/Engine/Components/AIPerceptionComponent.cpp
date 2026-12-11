#include "Engine/Components/AIPerceptionComponent.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Scene/World.h"
#include "Engine/AI/AllyQueries.h"
#include "Engine/AI/AIStimulus.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace uel {

    const char* AISenseName(AISense sense)
    {
        switch (sense) {
        case AISense::Sight:   return "Sight";
        case AISense::Hearing: return "Hearing";
        case AISense::Damage:  return "Damage";
        }
        return "?";
    }

    const PerceivedActor* AIPerceptionComponent::Find(EntityId id) const
    {
        for (const PerceivedActor& p : known) if (p.id == id) return &p;
        return nullptr;
    }

    const PerceivedActor* AIPerceptionComponent::NewestUnseen() const
    {
        const PerceivedActor* best = nullptr;
        for (const PerceivedActor& p : known)
            if (!p.visible && (!best || p.age < best->age)) best = &p;     // age が小さい＝新しく知った
        return best;
    }



    PerceivedActor* AIPerceptionComponent::FindMutable(EntityId id)
    {
        for (PerceivedActor& p : known) if (p.id == id) return &p;
        return nullptr;
    }

    void AIPerceptionComponent::Forget()
    {
        known.clear();
        timer = 0.0f;       // 起き上がったら、すぐ調べ直す
        stimulusReady = false;  // 倒れている間の出来事は聞かない（起き上がったら、その時の最新から読む。AI-8b）
        recentNoises.clear();
    }

    // id が狙える敵なら「知っている」にする（AI-8b）。見えている相手は、見えている情報のほうが新しいので変えない
    void AIPerceptionComponent::KnowIfEnemy(GameContext& ctx, EntityId id, AISense sense)
    {
        Entity* e = ctx.world.Get(id);
        if (!e || e == &ctx.self || !allyai::IsTargetable(ctx.self, *e)) return;
        const TransformComponent* et = e->GetComponent<TransformComponent>();
        if (!et) return;
        PerceivedActor* p = FindMutable(id);
        if (!p) { known.push_back(PerceivedActor{}); p = &known.back(); p->id = id; }
        if (p->visible) return;
        p->lastKnownPos = et->position;
        p->age = 0.0f;
        p->sense = sense;
    }

    // まだ読んでいない出来事を読む（AI-8b）。毎フレーム呼ぶ（読むだけなので軽い。1フレームに起きる出来事は数個）
    //   音（Noise）：聞こえる距離（hearingRange × 音の大きさ）の中なら、音を出した人と「何についての音か」の相手のうち、敵を知る。
    //               味方の銃声なら、撃たれている敵を知る（L4D のボットが、仲間の撃っている方を見るのと同じ）
    //   攻撃（Damage）：殴られたのが自分なら、殴った敵を知る（向きや距離に関係なく）
    void AIPerceptionComponent::ReadStimuli(GameContext& ctx, const XMFLOAT3& ear)
    {
        static constexpr float kNoiseShowTime = 1.0f;   // 表示の輪を出しておく時間（秒。static にするとラムダの中から使える）
        for (HeardNoise& n : recentNoises) n.age += ctx.dt;
        recentNoises.erase(std::remove_if(recentNoises.begin(), recentNoises.end(),
            [](const HeardNoise& n) { return n.age > kNoiseShowTime; }), recentNoises.end());

        const std::uint32_t latest = LatestStimulusSeq();
        if (!stimulusReady) {                       // 初めて：今から後の出来事だけを聞く
            lastStimulus = latest;
            stimulusReady = true;
            return;
        }
        for (std::uint32_t seq = lastStimulus + 1; seq <= latest; ++seq) {
            const AIStimulus* s = FindStimulus(seq);
            if (!s || s->world != &ctx.world) continue;     // 上書きされた・ほかの World の出来事
            if (s->type == AIStimulusType::Noise) {
                if (!useHearing) continue;
                const float dx = s->location.x - ear.x, dy = s->location.y - ear.y, dz = s->location.z - ear.z;
                const float range = hearingRange * s->loudness;
                if (dx * dx + dy * dy + dz * dz > range * range) continue;     // 聞こえない（平方根を取らずに比べる）
                if (recentNoises.size() < 8) recentNoises.push_back(HeardNoise{ s->location, 0.0f });
                KnowIfEnemy(ctx, s->instigator, AISense::Hearing);
                KnowIfEnemy(ctx, s->subject, AISense::Hearing);
            }
            else if (s->type == AIStimulusType::Damage) {
                if (!useDamage || s->subject != ctx.self.id) continue;     // 殴られたのが自分のときだけ
                KnowIfEnemy(ctx, s->instigator, AISense::Damage);
            }
        }
        lastStimulus = latest;
    }

    // 1フレームの流れ：
    //   1) 毎フレーム：見えていない相手の「知ってからの時間」を進め、倒れた・消えた・古くなった相手を忘れる（軽い）
    //   2) updateInterval ごと：距離と視野の角度で候補を絞り（線は飛ばさない）、候補に順番に線を飛ばして見えるかを決める（重い所）
    void AIPerceptionComponent::Tick(GameContext& ctx, const XMFLOAT3& eye, float yawDeg)
    {
        using namespace allyai;
        Entity& self = ctx.self;
        lastEye = eye;
        lastYaw = yawDeg;

        // 1) 古くする・忘れる
        for (PerceivedActor& p : known) if (!p.visible) p.age += ctx.dt;
        known.erase(std::remove_if(known.begin(), known.end(), [&](const PerceivedActor& p) {
            const Entity* e = ctx.world.Get(p.id);
            return !e || !IsTargetable(self, *e) || (!p.visible && p.age > maxAge);
            }), known.end());

        // 1b) 聞く・攻撃された（AI-8b）：まだ読んでいない出来事を、毎フレーム読む（視覚と違って線を飛ばさないので軽い）
        ReadStimuli(ctx, eye);

        timer -= ctx.dt;
        if (timer > 0.0f) return;
        timer = updateInterval;

        // 2a) 候補：敵対していて倒れていない相手のうち、距離と視野に入るもの。外れた相手は、見えていたなら「見えなくなった」にする
        const float yaw = yawDeg * 0.01745329f;
        const float fx = std::sin(yaw), fz = std::cos(yaw);                 // 体の正面（左手系・Y が上）
        const float cosHalf = std::cos(peripheralAngle * 0.5f * 0.01745329f);
        candidates.clear();
        for (const auto& slot : ctx.world.Slots()) {
            if (!slot || slot.get() == &self || !IsTargetable(self, *slot)) continue;
            const TransformComponent* et = slot->GetComponent<TransformComponent>();
            if (!et) continue;
            const float dx = et->position.x - eye.x, dz = et->position.z - eye.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            PerceivedActor* p = FindMutable(slot->id);
            const bool wasVisible = p && p->visible;
            const float radius = wasVisible ? loseSightRadius : sightRadius;
            const bool inAngle = d <= nearRadius || (d > 1e-4f && (dx * fx + dz * fz) / d >= cosHalf);
            if (d > radius || !inAngle) {
                if (wasVisible) { p->visible = false; p->age = 0.0f; }     // ここから「覚えているだけ」になる
                continue;
            }
            if (wasVisible) p->lastKnownPos = et->position;     // 見えている間は今の位置（線は順番が来たときに調べ直す）
            candidates.push_back(slot->id);
        }

        // 2b) 線：候補を順番に、1回に maxTracesPerUpdate 本まで。調べられなかった相手は前の結果のまま、次の回に先に調べる
        const int n = static_cast<int>(candidates.size());
        if (n == 0) return;
        const int traces = (std::min)(n, (std::max)(1, maxTracesPerUpdate));
        const int start = traceCursor % n;
        for (int k = 0; k < traces; ++k) {
            const EntityId id = candidates[(start + k) % n];
            Entity* e = ctx.world.Get(id);
            if (!e) continue;
            XMFLOAT3 dir; float len;
            const bool seen = CanSee(ctx, *e, eye, dir, len);     // 弾と同じ線（間に壁・味方がいないか）
            PerceivedActor* p = FindMutable(id);
            if (seen) {
                const TransformComponent* et = e->GetComponent<TransformComponent>();
                if (!p) { known.push_back(PerceivedActor{}); p = &known.back(); p->id = id; }
                p->visible = true;
                p->age = 0.0f;
                p->sense = AISense::Sight;
                if (et) p->lastKnownPos = et->position;
            }
            else if (p && p->visible) {
                p->visible = false;
                p->age = 0.0f;
            }
        }
        traceCursor = (start + traces) % n;
    }


} // namespace uel
