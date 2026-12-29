#include "Engine/Game/NavBake.h"
#include "Engine/Game/NavGeometry.h"
#include "Engine/AI/EngineNavGrid.h"
#include "Engine/Physics/GroundQuery.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace DirectX;

namespace uel {

    void BakeNavForWorld(EngineNavGrid& nav, World& world, MeshCache& cache, ID3D11Device* device)
    {
        // 範囲の箱と、地面になるメッシュを先に集めておく（NavMesh と共用。NAV-1b。Game/NavGeometry）。
        // マスは数万あるので、マスごとに Scene を探したり、Mesh を探し直したりしない
        const NavSources src = CollectNavSources(world, cache, device);
        if (!src.hasBounds) {                               // 箱が無い：今までどおり
            nav.Configure({ 0.0f, 0.0f, 0.0f }, 1.0f, 60, 60);
            nav.Bake(world);
            return;
        }
        const float cell = (std::max)(0.1f, src.cellSize);
        const int cols = (std::max)(1, (std::min)(1024, (int)std::ceil(src.half.x * 2.0f / cell)));    // 大きすぎる箱は 1024 マスまで
        const int rows = (std::max)(1, (std::min)(1024, (int)std::ceil(src.half.z * 2.0f / cell)));
        nav.Configure(src.center, cell, cols, rows);

        NavGroundSettings s;
        s.minY = src.center.y - src.half.y;
        s.maxY = src.center.y + src.half.y;
        s.maxStep = src.maxStep;
        nav.Bake(world, [&src](float x, float z, float maxY, float& outY) {
            bool found = false;
            float best = -FLT_MAX;
            for (const NavSourceMesh& g : src.meshes) {
                float y;
                if (RaycastGroundColumn(*g.mesh, XMLoadFloat4x4(&g.world), x, z, y, maxY, g.noCollision) && y > best) { best = y; found = true; }
            }
            if (found) outY = best;
            return found;
            }, s);
    }

} // namespace uel