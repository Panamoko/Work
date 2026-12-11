#include "Engine/AI/AIStimulus.h"

namespace uel {
    namespace {
        // 輪のバッファ。番号 seq の出来事は ring[seq % kStimulusCapacity] に入る
        AIStimulus    g_ring[kStimulusCapacity];
        std::uint32_t g_latest = 0;

        AIStimulus& Push()
        {
            ++g_latest;
            AIStimulus& s = g_ring[g_latest % kStimulusCapacity];
            s = AIStimulus{};
            s.seq = g_latest;
            return s;
        }
    }

    void ReportNoiseEvent(const World& world, const DirectX::XMFLOAT3& location, float loudness, EntityId instigator, EntityId subject)
    {
        AIStimulus& s = Push();
        s.world = &world;
        s.type = AIStimulusType::Noise;
        s.location = location;
        s.loudness = loudness;
        s.instigator = instigator;
        s.subject = subject;
    }

    void ReportDamageEvent(const World& world, EntityId damaged, EntityId instigator, const DirectX::XMFLOAT3& location)
    {
        AIStimulus& s = Push();
        s.world = &world;
        s.type = AIStimulusType::Damage;
        s.location = location;
        s.instigator = instigator;
        s.subject = damaged;
    }

    std::uint32_t LatestStimulusSeq() { return g_latest; }

    const AIStimulus* FindStimulus(std::uint32_t seq)
    {
        if (seq == 0 || seq > g_latest || g_latest - seq >= static_cast<std::uint32_t>(kStimulusCapacity)) return nullptr;
        return &g_ring[seq % kStimulusCapacity];
    }

} // namespace uel
