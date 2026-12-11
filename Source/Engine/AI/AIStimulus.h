#pragma once
#include "Engine/Scene/EntityId.h"
#include <DirectXMath.h>
#include <cstdint>

namespace uel {
    class World;

    // AI に知らせる出来事（AI-8b。UE の UAISense_Hearing::ReportNoiseEvent / UAISense_Damage::ReportDamageEvent に当たる）。
    //
    // 使い方：
    //   ・出来事を起こす側（撃った・殴った）は Report… を1行呼ぶだけ。誰が聞くかは知らなくてよい（ゲームの処理が AI を知らずに済む）。
    //   ・聞く側（AIPerceptionComponent）は、毎フレーム「まだ読んでいない番号」の出来事だけを読む。
    //
    // 作り：
    //   ・アプリに1つの、決まった大きさの輪のバッファ（kStimulusCapacity 個。古い物から上書き）。出来事には通し番号を付ける。
    //     聞く側は「最後に読んだ番号」を覚えておき、それより後の番号だけを読む。だから消す処理（毎フレームの掃除）が要らない。
    //   ・Play 用と編集用の World を混ぜないよう、出来事に World のアドレスを入れ、聞く側は自分の World の物だけを読む。
    //   ・聞く側は、初めて読むときに「今の最新の番号」から始める（前の Play の古い出来事を聞かない）。
    //   ・Entity は EntityId で持つ（消えた相手は generation で分かる）。
    // 制限：1フレームに kStimulusCapacity 個より多く起きると、読む前に上書きされる物が出る（今のゲームでは 1 フレームに数個）。
    enum class AIStimulusType : std::uint8_t { Noise, Damage };

    struct AIStimulus {
        std::uint32_t     seq = 0;              // 通し番号（1 から。0 は「無し」）
        const World* world = nullptr;      // どの World で起きたか
        AIStimulusType    type = AIStimulusType::Noise;
        DirectX::XMFLOAT3 location{ 0.0f, 0.0f, 0.0f };   // 起きた場所（音の出た所・殴った敵の位置）
        float             loudness = 1.0f;      // 音の大きさ（聞こえる距離に掛ける。Noise だけ）
        EntityId          instigator;           // 起こした人（撃った人・殴った敵）
        EntityId          subject;              // Noise：何についての音か（弾が当たった相手。無ければ無効）／ Damage：殴られた人
    };

    constexpr int kStimulusCapacity = 64;

    // 音を知らせる（銃声など）。subject は「何についての音か」（弾が当たった敵など。無ければ無効な EntityId）
    void ReportNoiseEvent(const World& world, const DirectX::XMFLOAT3& location, float loudness, EntityId instigator, EntityId subject = {});
    // 攻撃されたことを知らせる（damaged が殴られた人、instigator が殴った人、location は殴った人の位置）
    void ReportDamageEvent(const World& world, EntityId damaged, EntityId instigator, const DirectX::XMFLOAT3& location);

    // いちばん新しい出来事の番号（まだ何も起きていなければ 0）
    std::uint32_t LatestStimulusSeq();
    // 番号 seq の出来事（もう上書きされた・まだ無い番号なら nullptr）
    const AIStimulus* FindStimulus(std::uint32_t seq);

} // namespace uel
