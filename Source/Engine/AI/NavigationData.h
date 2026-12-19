#pragma once
#include <DirectXMath.h>
#include <vector>

namespace uel {

    // 経路探索のデータの共通の入口（NAV-0）。UE の ANavigationData（ARecastNavMesh の親のクラス）に当たる。
    //
    // AI（AllyComponent・OpponentComponent）は GameContext::nav でこの型だけを受け取り、
    // 中身が今の NavGrid（EngineNavGrid）か、これから作る NavMesh（Recast & Detour。NAV-1?）かを知らない。
    // だから NavMesh に替えても、AI の側のコードは変えなくてよい（依存を逆にする。差し替えられる部品＝Strategy パターン）。
    class NavigationData {
    public:
        virtual ~NavigationData() = default;

        // start から goal までの経路の点を outPath に入れる（UE の FindPathSync）。
        // start や goal が歩けない所なら、近くの歩ける所から探す。見つからなければ false（outPath は空）
        virtual bool FindPath(DirectX::XMFLOAT3 start, DirectX::XMFLOAT3 goal,
            std::vector<DirectX::XMFLOAT3>& outPath) const = 0;

        // その場所が歩ける所か（範囲の外は false）。AI 仲間が「離れる」ときに、歩けない所へ出ないために使う（AI-9d）
        virtual bool IsWalkable(DirectX::XMFLOAT3 p) const = 0;
    };

} // namespace uel