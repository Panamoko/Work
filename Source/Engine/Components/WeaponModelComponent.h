#pragma once
#include "Engine/Components/Component.h"
#include <DirectXMath.h>
#include <string>

namespace uel {

    // 手に持つ武器のモデルを、スキンドメッシュの骨に付けて見せる部品（見た目だけ。ダメージや弾は Game/Weapon）。
    // UE で言うと、武器の Mesh を Skeletal Mesh の「ソケット」に AttachToComponent し、相対位置（オフセット）で合わせるのと同じ。
    //
    // 武器を別の Entity（MeshRenderer）にしなかった理由：このエンジンでは、表示中の MeshRenderer がすべて
    // 壁・地面の当たり判定になる。手に持った武器が自分の弾を止めたり、地面として扱われたりしてしまう。
    //
    // 見た目-3：回復中の持ち替え、一人称の武器の動き（反動・歩きの揺れ・リロード・持ち替え）、銃口の位置を足した。
    // 一人称の動きはアニメのクリップを使わず、計算で作る（手続き型アニメーション。FPS の武器でよく使われる作り方）。
    class WeaponModelComponent : public Component {
    public:
        std::unique_ptr<Component> Clone() const override { return std::make_unique<WeaponModelComponent>(*this); }
        void Update(GameContext& ctx) override;                 // Play 中だけ呼ばれる

        // ---- 設定（保存する）----
        std::string meshPath;                                   // 武器のモデル（スキンの無い .glb）
        std::string healMeshPath;                               // 回復している間だけ持つ武器（空なら持ち替えない。Support 用）
        std::string boneName = "WeaponContainer";               // 付ける骨（SUP・ATK・TANK のモデルは、この名前の骨が右手の先にある）
        DirectX::XMFLOAT3 offsetPos{ 0.0f, 0.0f, 0.0f };        // 骨から見た位置（m）
        DirectX::XMFLOAT3 offsetRot{ 0.0f, 90.0f, 90.0f };      // 骨から見た向き（度）。初めの値は、銃が骨の前を向く向き
        float             scale = 1.0f;                         // 大きさ。骨の拡大（SUP などは 1.8 倍）は受けない

        // 一人称のとき：手の骨ではなくカメラに付ける（UE のビューモデル）。x = 右、y = 上、z = 前（m）
        DirectX::XMFLOAT3 fpPos{ 0.24f, -0.28f, 0.65f };
        DirectX::XMFLOAT3 fpRot{ 0.0f, 0.0f, 0.0f };
        float fpRecoilBack = 0.06f;                             // 撃ったとき、武器が手前に下がる量（m）
        float fpRecoilUp = 4.0f;                                // 撃ったとき、銃口が跳ね上がる角度（度）
        float fpSway = 0.012f;                                  // 歩いているときの揺れの大きさ（m）

        bool visible = true;

        // 今持っている武器のモデル（回復中なら healMeshPath）
        const std::string& CurrentMesh() const { return (showHeal && !healMeshPath.empty()) ? healMeshPath : meshPath; }

        // 武器のモデル → 骨（または、カメラ）の行列。拡大 → 回転 → 移動 の順（Transform と同じ）。
        // 一人称では、計算で作った動き（animPos / animPitch）を最後に足す
        DirectX::XMMATRIX OffsetMatrix(bool firstPerson) const {
            using namespace DirectX;
            const XMFLOAT3& r = firstPerson ? fpRot : offsetRot;
            XMMATRIX m = XMMatrixScaling(scale, scale, scale)
                * XMMatrixRotationRollPitchYaw(XMConvertToRadians(r.x), XMConvertToRadians(r.y), XMConvertToRadians(r.z));
            if (!firstPerson) return m * XMMatrixTranslation(offsetPos.x, offsetPos.y, offsetPos.z);
            return m * XMMatrixRotationX(XMConvertToRadians(animPitch))
                * XMMatrixTranslation(fpPos.x + animPos.x, fpPos.y + animPos.y, fpPos.z + animPos.z);
        }

        // ---- 実行時だけの値（保存しない）。RenderSystem::RenderWeapons が描くときに書き、HUD が線の始まりに使う ----
        DirectX::XMFLOAT3 muzzlePos{ 0.0f, 0.0f, 0.0f };        // 銃口の位置。muzzleInCamera なら「カメラから見た位置」、そうでなければワールド
        bool muzzleInCamera = false;
        bool hasMuzzle = false;                                 // 武器を描いたか（false なら muzzlePos は使わない）

    private:
        // 一人称の動き（Update が計算する）
        DirectX::XMFLOAT3 animPos{ 0.0f, 0.0f, 0.0f };          // 位置のずれ（m）
        float animPitch = 0.0f;                                 // 縦の傾き（度。+ で銃口が下がる）

        bool  showHeal = false;         // 今、回復の武器を持っている
        float healHold = 0.0f;          // 回復が途切れても、まだ持ち替えない残り時間（線が一瞬切れたときに、ぱたぱた替わらないように）
        float lowered = 0.0f;           // 持ち替え・リロードで武器を下げている割合（0 = 構えている、1 = 下げきった）
        int   lastAmmo = -1;            // 前のフレームの弾の残り（減ったら「撃った」）
        float recoil = 0.0f;            // 反動の強さ（撃つと 1 になり、すぐ 0 へ戻る）
        float walkPhase = 0.0f, walkAmount = 0.0f;              // 歩きの揺れの進み具合と、今の強さ（0〜1）
        DirectX::XMFLOAT3 lastPos{ 0.0f, 0.0f, 0.0f };
        bool  hasLastPos = false;
    };

} // namespace uel
