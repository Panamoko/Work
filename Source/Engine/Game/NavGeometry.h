#pragma once
#include <DirectXMath.h>
#include <cstdint>
#include <memory>
#include <vector>

struct ID3D11Device;

namespace uel {
    class World; class MeshCache; class Mesh;

    // 経路探索の材料を Scene から集める（NAV-1b。UE の Navigation Octree ＋ FRecastGeometryExport に当たる）。
    //
    // NavGrid（Game/NavBake）と NavMesh（NAV-1c）は、作り方は違うが「どれを地面として見るか」は同じでなければならない。
    // その決まりをここ1か所に置き、両方が同じ一覧を使う：
    //   ・表示中の MeshRenderer だけ（assetId が空なら立方体）
    //   ・当たり判定なしのサブメッシュ（草・花・海など。5-4b）は除く
    //   ・範囲の箱（NavBounds）の Entity 自身のメッシュは除く

    // 地面になるメッシュ1つ
    struct NavSourceMesh {
        std::shared_ptr<Mesh> mesh;
        DirectX::XMFLOAT4X4 world;
        const std::vector<uint8_t>* noCollision;    // MeshRendererComponent の配列を指すだけ（写さない）
    };

    // 集めた材料。noCollision が World の中を指すので、作っている間だけ使う（とっておかない）
    struct NavSources {
        bool hasBounds = false;                         // NavBounds が Scene にあるか。無ければ meshes も空
        DirectX::XMFLOAT3 center{ 0.0f, 0.0f, 0.0f };   // 箱の真ん中
        DirectX::XMFLOAT3 half{ 0.0f, 0.0f, 0.0f };     // 箱の半分の大きさ
        float cellSize = 1.0f;                          // NavBounds のマスの大きさ・登れる段差（NavGrid が使う）
        float maxStep = 1.0f;
        std::vector<NavSourceMesh> meshes;
    };

    // ワールドの三角形の一覧（Recast に渡す形：頂点は x, y, z の順に並べた float、三角形は頂点の番号3つ）
    struct NavTriangles {
        std::vector<float> verts;
        std::vector<int>   tris;
        int VertCount() const { return (int)(verts.size() / 3); }
        int TriCount() const { return (int)(tris.size() / 3); }
    };

    // Scene を1回見て、材料を集める（箱は最初に見つかった1つ）。メッシュがまだ読まれていなければ、ここで読む
    NavSources CollectNavSources(World& world, MeshCache& cache, ID3D11Device* device);

    // 材料のメッシュから、箱に少しでも重なる三角形だけをワールドの座標で取り出す（NavMesh 用）
    NavTriangles BuildNavTriangles(const NavSources& src);

} // namespace uel