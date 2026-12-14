#pragma once
#include "Engine/Scene/EntityId.h"
#include <DirectXMath.h>

namespace uel {
    struct GameContext;
    class Entity;
    class TransformComponent;
    class SupportComponent;
    class AIPerceptionComponent;

    // AI 仲間が周りを調べる関数（AI-3）。AI-2 までは AllyComponent.cpp の中にあった物を、中身を変えずに移した。
    // BT の Service（AI/AllyServices。相手を選ぶ）と Task（AI/AllyTasks・AI/AllyHandTasks）と、木より先の確かめ（AllyComponent::RefreshBlackboard）の
    // 両方が使うので、1か所にまとめた。
    namespace allyai {

        // 今の敵より、これ（m）以上近い敵がいるときだけ乗り換える（敵の OpponentComponent と同じ考え方）
        constexpr float kRetargetMargin = 1.0f;
        // 見えなかった敵を、候補から外しておく時間（秒）。この間は、その敵へ乗り換えようとしない（レイも飛ばさない）
        constexpr float kBlockedMemory = 1.0f;
        // 回復している相手より、HP の割合がこれ以上低い味方がいるときだけ乗り換える（0.2 = 20%）
        constexpr float kHealSwitchMargin = 0.2f;
        // 起こしに行く相手を探す距離（m。水平。4-3）
        constexpr float kReviveSearchRange = 40.0f;
        // 起こしに行くとき、相手にここ（m）まで近づいたら止まる（4-3。起こせる距離 2m より内側。AI-4 で AllyComponent.cpp から移した）
        constexpr float kReviveReach = 1.2f;
        // 起こせる距離（m。水平。プレイヤーと同じ 2m。4-3。AI-5 で AllyComponent.cpp から移した）
        constexpr float kReviveRange = 2.0f;
        // 味方（AI 仲間・プレイヤー）とこれ（m。中心どうし。水平）より近づいたら離れる（AI-9d。起こす距離 1.2m より小さくして、蘇生のじゃまをしない）
        constexpr float kPersonalSpace = 0.9f;
        // 離れるときの速さの上限（m/s。AI-9d）
        constexpr float kSeparationSpeed = 3.0f;
        // XZ 平面での距離（高さの違いは見ない）
        float DistXZ(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b);

        // 狙える敵か：敵対する陣営で、HP が残っている（倒れている最中の敵は HP 0 なので入らない）
        bool IsTargetable(const Entity& self, const Entity& e);

        // 射程 range の中で、いちばん近い狙える敵。avoid（少し前に見えなかった敵）は選ばない。
        // 距離だけで選び、見えるかどうか（レイ）はここでは調べない（候補ごとにレイを飛ばすと重いので、選んだ1体だけを調べる）
        Entity* FindNearestEnemy(GameContext& ctx, const Entity& self, const DirectX::XMFLOAT3& from, float range, EntityId avoid, float& outDist);
        // FindNearestEnemy と同じ選び方を、World 全体ではなく「知っている敵」（AIPerceptionComponent の一覧）の中で行う（AI-8c）。
// 距離は今の位置で測る（知っていれば、どこにいるかは分かっている扱い。見えるかは選んだ後に CanSee で調べる）
        Entity* FindNearestKnownEnemy(GameContext& ctx, const Entity& self, const AIPerceptionComponent& perception,
            const DirectX::XMFLOAT3& from, float range, EntityId avoid, float& outDist);

        // 狙う点：ヒットボックスがあれば胴体の真ん中、無ければ足元から 1m 上
        DirectX::XMFLOAT3 AimPoint(const Entity& e, const TransformComponent& et);

        // 撃つ位置 origin から敵が見えるか（間に壁や味方がいないか）。弾と同じ線（TraceShot）で調べ、最初に当たった物がその敵なら見える。
        // 見えるときは、狙う点への向き（長さ 1）と距離も返す。撃つ本人（ctx.self）は線に当たらない
        bool CanSee(GameContext& ctx, Entity& enemy, const DirectX::XMFLOAT3& origin, DirectX::XMFLOAT3& outDir, float& outLen);

        // HP の割合（0〜1）。HP を持たない物は -1
        float HpRatio(const Entity& e);

        // 回復できる相手か：自分か味方の陣営で、HP が残っている（HP 0 の戦闘不能は回復しない。蘇生は別の仕組み＝段階 4）
        bool IsHealable(const Entity& self, const Entity& e);

        // 回復を続けてよいか（線の壁は見ない。見るのは選び直すときだけ）：回復できる相手で、満タンでなく、届く距離にいる（自分なら距離は見ない）
        bool KeepHealTarget(const Entity& self, const TransformComponent& selfT, const SupportComponent& support, const Entity& target);

        // 起こしに行く相手（4-3）：range の中で、ダウンしている味方（プレイヤーも）のうち、いちばん近い1人。
        // ほかの人が起こしている・起こしに向かっている（予約している）相手は選ばない
        Entity* FindDownedToRevive(GameContext& ctx, const Entity& self, const DirectX::XMFLOAT3& from, float range);

    } // namespace allyai
} // namespace uel
