#include "Engine/Game/NavGeometry.h"
#include "Engine/Scene/World.h"
#include "Engine/Assets/MeshCache.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/MeshRendererComponent.h"
#include "Engine/Components/NavBoundsComponent.h"
#include <algorithm>
#include <utility>

using namespace DirectX;

namespace uel {

    NavSources CollectNavSources(World& world, MeshCache& cache, ID3D11Device* device)
    {
        NavSources out;

        // 範囲の箱（最初に見つかった1つ）。Transform が無ければ、箱が無いのと同じ扱い
        const Entity* boundsEntity = nullptr;
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            const auto* b = slot->GetComponent<NavBoundsComponent>();
            if (!b) continue;
            if (const auto* t = slot->GetComponent<TransformComponent>()) {
                out.hasBounds = true;
                out.center = t->position;
                out.half = { b->halfX, b->halfY, b->halfZ };
                out.cellSize = b->cellSize;
                out.maxStep = b->maxStep;
                boundsEntity = slot.get();
            }
            break;
        }
        if (!out.hasBounds) return out;

        // 地面になるメッシュ。箱の Entity 自身のメッシュ（「+ 作成」で付く立方体）は除く
        for (const auto& slot : world.Slots()) {
            if (!slot || slot.get() == boundsEntity) continue;
            const auto* mr = slot->GetComponent<MeshRendererComponent>();
            const auto* t = slot->GetComponent<TransformComponent>();
            if (!mr || !mr->visible || !t) continue;
            auto mesh = mr->assetId.empty() ? cache.GetCube(device) : cache.GetOrLoad(device, mr->assetId);
            if (!mesh || !mesh->IsValid()) continue;
            out.meshes.push_back({ mesh, t->GetWorldMatrix(), &mr->noCollisionSubmesh });
        }
        return out;
    }

    NavTriangles BuildNavTriangles(const NavSources& src)
    {
        NavTriangles out;
        if (!src.hasBounds) return out;
        const XMFLOAT3 lo{ src.center.x - src.half.x, src.center.y - src.half.y, src.center.z - src.half.z };
        const XMFLOAT3 hi{ src.center.x + src.half.x, src.center.y + src.half.y, src.center.z + src.half.z };

        std::vector<XMFLOAT3> wp;       // このメッシュの頂点（ワールド）
        std::vector<int> remap;         // メッシュの頂点の番号 → 出力の頂点の番号（まだ使っていなければ -1）
        for (const NavSourceMesh& s : src.meshes) {
            const std::vector<XMFLOAT3>& pos = s.mesh->Positions();
            const std::vector<uint32_t>& idx = s.mesh->Indices();
            if (pos.empty() || idx.empty()) continue;

            // 頂点は三角形どうしで共有しているので、先に1回ずつワールドへ移す
            const XMMATRIX world = XMLoadFloat4x4(&s.world);
            wp.resize(pos.size());
            XMVector3TransformCoordStream(wp.data(), sizeof(XMFLOAT3), pos.data(), sizeof(XMFLOAT3), pos.size(), world);
            remap.assign(pos.size(), -1);

            // スケールがマイナス（鏡）なら面の表裏が入れかわるので、頂点の順番を戻す（Recast は面の向きで「上を向いた床」を見分ける）
            const bool mirrored = XMVectorGetX(XMMatrixDeterminant(world)) < 0.0f;

            const std::vector<Mesh::Submesh>& subs = s.mesh->GetSubmeshes();
            for (size_t si = 0; si < subs.size(); ++si) {
                if (s.noCollision && si < s.noCollision->size() && (*s.noCollision)[si]) continue;    // 当たり判定なし
                const size_t begin = subs[si].indexOffset;
                const size_t end = (std::min)(begin + subs[si].indexCount, idx.size());
                for (size_t i = begin; i + 2 < end; i += 3) {
                    uint32_t v[3] = { idx[i], idx[i + 1], idx[i + 2] };
                    if (v[0] >= pos.size() || v[1] >= pos.size() || v[2] >= pos.size()) continue;
                    const XMFLOAT3& a = wp[v[0]];
                    const XMFLOAT3& b = wp[v[1]];
                    const XMFLOAT3& c = wp[v[2]];
                    // 3点とも箱の同じ側の外にある三角形は、箱に重ならない
                    if ((std::max)({ a.x, b.x, c.x }) < lo.x || (std::min)({ a.x, b.x, c.x }) > hi.x) continue;
                    if ((std::max)({ a.y, b.y, c.y }) < lo.y || (std::min)({ a.y, b.y, c.y }) > hi.y) continue;
                    if ((std::max)({ a.z, b.z, c.z }) < lo.z || (std::min)({ a.z, b.z, c.z }) > hi.z) continue;
                    if (mirrored) std::swap(v[1], v[2]);
                    for (uint32_t vi : v) {
                        int& r = remap[vi];
                        if (r < 0) {                        // 使う頂点だけを足す
                            r = out.VertCount();
                            out.verts.push_back(wp[vi].x);
                            out.verts.push_back(wp[vi].y);
                            out.verts.push_back(wp[vi].z);
                        }
                        out.tris.push_back(r);
                    }
                }
            }
        }
        return out;
    }

} // namespace uel