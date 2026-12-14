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
    class WeaponModelComponent : public Component {
    public:
        std::unique_ptr<Component> Clone() const override { return std::make_unique<WeaponModelComponent>(*this); }

        // ---- 設定（保存する）----
        std::string meshPath;                                   // 武器のモデル（スキンの無い .glb）
        std::string boneName = "WeaponContainer";               // 付ける骨（SUP・ATK・TANK のモデルは、この名前の骨が右手の先にある）
        DirectX::XMFLOAT3 offsetPos{ 0.0f, 0.0f, 0.0f };        // 骨から見た位置（m）
        DirectX::XMFLOAT3 offsetRot{ 0.0f, 90.0f, 90.0f };      // 骨から見た向き（度）。初めの値は、銃が骨の前を向く向き
        float             scale = 1.0f;                         // 大きさ。骨の拡大（SUP などは 1.8 倍）は受けない

        // 一人称のとき：手の骨ではなくカメラに付ける（UE のビューモデル）。x = 右、y = 上、z = 前（m）
        DirectX::XMFLOAT3 fpPos{ 0.24f, -0.28f, 0.65f };
        DirectX::XMFLOAT3 fpRot{ 0.0f, 0.0f, 0.0f };

        bool visible = true;

        // 武器のモデル → 骨（または、カメラ）の行列。拡大 → 回転 → 移動 の順（Transform と同じ）
        DirectX::XMMATRIX OffsetMatrix(bool firstPerson) const {
            using namespace DirectX;
            const XMFLOAT3& p = firstPerson ? fpPos : offsetPos;
            const XMFLOAT3& r = firstPerson ? fpRot : offsetRot;
            return XMMatrixScaling(scale, scale, scale)
                * XMMatrixRotationRollPitchYaw(XMConvertToRadians(r.x), XMConvertToRadians(r.y), XMConvertToRadians(r.z))
                * XMMatrixTranslation(p.x, p.y, p.z);
        }
    };

} // namespace uel
