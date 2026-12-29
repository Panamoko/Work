#pragma once
#include "Engine/Editor/GuideOverlay.h"     // OverlayView・EntityId

struct ID3D11Device;

namespace uel {
    class World;

    // 当たり判定の表示（HB-1）。ViewportPanel.cpp の「ヒットボックスの表示」から移した。
    // 出すのは HitboxComponent を持つ Entity で、showAll（Viewport の「当たり判定」）なら全員、そうでなければ編集中に選んでいる Entity だけ。
    //   ・SkinnedMesh があれば、骨に付いて動くカプセル（モデルから自動で作った形。色は部位：頭 赤・胴 水色・腕 黄・脚 緑）。
    //     このときの今の形（胴のカプセル＋頭の球）は、比べるために薄い灰色
    //   ・骨の形が無い（SkinnedMesh が無い・骨の行列がまだ無い）ときは、今までどおり胴のカプセル（水色）と頭の球（赤）
    // 弾が使う形は、HB-1 ではまだ今の形のまま（骨の形は見るだけ）
    void DrawHitboxOverlay(ImDrawList* dl, World& world, const OverlayView& v, ID3D11Device* device,
        EntityId selected, bool playMode, bool showAll);

} // namespace uel