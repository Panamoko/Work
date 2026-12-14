#include "Engine/Systems/RenderSystem.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/MeshRendererComponent.h"
#include "Engine/Graphics/MeshShader.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Assets/MeshCache.h"
#include "Engine/Graphics/EngineShadowMap.h"
#include "Engine/Graphics/SkinnedMeshShader.h"
#include "Engine/Assets/SkinnedModelCache.h"
#include "Engine/Components/SkinnedMeshComponent.h"
#include "Engine/Animation/AnimationPose.h"
#include "Engine/Components/ShaderComponent.h"
#include "Engine/Components/WeaponModelComponent.h"

#include <algorithm>
#include <cfloat>
#include <unordered_map>

namespace uel {

    void RenderSystem::Render(World& world, MeshShader& shader, const Mesh& fallbackMesh,
        MeshCache& cache, ID3D11Device* device,
        ID3D11DeviceContext* context, const DirectX::XMFLOAT4X4& viewProj)
    {
        for (const auto& slot : world.Slots())
        {
            if (!slot) continue;
            Entity* e = slot.get();
            auto* t = e->GetComponent<TransformComponent>();
            auto* m = e->GetComponent<MeshRendererComponent>();
            if (!t || !m || !m->visible) continue;

            const Mesh* meshToDraw = &fallbackMesh;   // assetId         Η     
            if (!m->assetId.empty()) {
                std::shared_ptr<Mesh> gm = cache.GetOrLoad(device, m->assetId);
                if (gm && gm->IsValid()) meshToDraw = gm.get();
            }
            const ShaderComponent* sc = e->GetComponent<ShaderComponent>();
            const ShadingParams shading = sc ? sc->params : ShadingParams{};
            shader.Draw(context, *meshToDraw, t->GetWorldMatrix(), viewProj, m->color, shading,
                &m->hiddenSubmesh, &m->submeshRole, m->firstPerson);
        }
    }
    void RenderSystem::RenderShadow(World& world, EngineShadowMap& shadow, const Mesh& fallbackMesh,
        MeshCache& cache, ID3D11Device* device, ID3D11DeviceContext* context)
    {
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            Entity* e = slot.get();
            auto* t = e->GetComponent<TransformComponent>();
            auto* m = e->GetComponent<MeshRendererComponent>();
            if (!t || !m || !m->visible) continue;
            const Mesh* mesh = &fallbackMesh;
            if (!m->assetId.empty()) { auto sp = cache.GetOrLoad(device, m->assetId); if (sp && sp->IsValid()) mesh = sp.get(); }
            shadow.DrawMesh(context, *mesh, t->GetWorldMatrix());
        }
    }

    namespace {
        // AnimationSystem    v Z     p        ΂    g   B
        //  ܂      Ƃ  i W   C   g ̐       Ȃ  Ƃ  j     A   ̏ Ōv Z    B
        const std::vector<DirectX::XMFLOAT4X4>& PaletteOf(const SkinnedMeshComponent& sk, const SkinnedModel& cpu,
            std::vector<DirectX::XMFLOAT4X4>& fallback)
        {
            if (!sk.palette.empty() && sk.palette.size() == cpu.skeleton.joints.size()) return sk.palette;
            const AnimationClip* clip =
                (sk.clipIndex >= 0 && sk.clipIndex < (int)cpu.clips.size()) ? &cpu.clips[sk.clipIndex] : nullptr;
            EvaluatePalette(cpu.skeleton, clip, sk.time, fallback);
            return fallback;
        }
    }

    void RenderSystem::RenderSkinned(World& world, SkinnedMeshShader& shader, SkinnedModelCache& cache,
        ID3D11Device* device, ID3D11DeviceContext* context, const DirectX::XMFLOAT4X4& viewProj)
    {
        std::vector<DirectX::XMFLOAT4X4> fallback;
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            Entity* e = slot.get();
            auto* t = e->GetComponent<TransformComponent>();
            auto* sk = e->GetComponent<SkinnedMeshComponent>();
            if (!t || !sk || !sk->visible || sk->assetPath.empty()) continue;

            auto model = cache.GetOrLoad(device, sk->assetPath, sk->animPath);
            if (!model || !model->Valid()) continue;

            const auto& palette = PaletteOf(*sk, model->Cpu(), fallback);
            const ShaderComponent* sc = e->GetComponent<ShaderComponent>();
            const ShadingParams shading = sc ? sc->params : ShadingParams{};
            shader.Draw(context, *model, t->GetWorldMatrix(), viewProj, sk->color, shading, palette);
        }
    }

    void RenderSystem::RenderShadowSkinned(World& world, EngineShadowMap& shadow, SkinnedModelCache& cache,
        ID3D11Device* device, ID3D11DeviceContext* context)
    {
        std::vector<DirectX::XMFLOAT4X4> fallback;
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            Entity* e = slot.get();
            auto* t = e->GetComponent<TransformComponent>();
            auto* sk = e->GetComponent<SkinnedMeshComponent>();
            if (!t || !sk || !sk->visible || sk->assetPath.empty()) continue;

            auto model = cache.GetOrLoad(device, sk->assetPath, sk->animPath);
            if (!model || !model->Valid()) continue;

            //  { `  Ɠ    p   ŉe 𗎂Ƃ  i v Z ͂  Ȃ  BAnimationSystem  ̌  ʂ ǂނ    j
            shadow.DrawSkinned(context, *model, t->GetWorldMatrix(), PaletteOf(*sk, model->Cpu(), fallback));
        }
    }

    namespace {

        // 武器のモデルの銃口（先端の真ん中）。前（+z）のいちばん先から 2cm の中にある頂点の平均で求める。
        // 武器ごとに手で入力しなくて済む。モデルごとに1回だけ計算して覚える（毎フレームは頂点を見ない）
        DirectX::XMFLOAT3 MuzzleOf(const Mesh& mesh)
        {
            static std::unordered_map<const Mesh*, DirectX::XMFLOAT3> cache;    // Mesh は MeshCache がアプリの終わりまで持つ
            auto it = cache.find(&mesh);
            if (it != cache.end()) return it->second;

            float tip = -FLT_MAX;
            for (const auto& p : mesh.Positions()) tip = (std::max)(tip, p.z);
            float x = 0.0f, y = 0.0f; int n = 0;
            for (const auto& p : mesh.Positions())
                if (p.z > tip - 0.02f) { x += p.x; y += p.y; ++n; }
            const DirectX::XMFLOAT3 m = (n > 0) ? DirectX::XMFLOAT3{ x / n, y / n, tip } : DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f };
            cache[&mesh] = m;
            return m;
        }



        // 武器を付ける骨のワールド行列（武器のオフセット × 骨 × キャラ）。骨が見つからなければ false
        bool WeaponWorldOnBone(const WeaponModelComponent& wm, const SkinnedMeshComponent& sk, const TransformComponent& t,
            SkinnedModelCache& models, ID3D11Device* device, DirectX::XMFLOAT4X4& out)
        {
            using namespace DirectX;
            auto model = models.GetOrLoad(device, sk.assetPath, sk.animPath);
            if (!model || !model->Valid()) return false;
            const int bone = model->Cpu().skeleton.Find(wm.boneName);
            if (bone < 0 || bone >= (int)sk.boneGlobal.size()) return false;

            // 骨の行列から拡大を取り除く（向きの3行を長さ 1 にする）。
            // SUP・ATK・TANK の骨は 1.8 倍になっているので、そのまま掛けると武器まで 1.8 倍になる
            XMMATRIX b = XMLoadFloat4x4(&sk.boneGlobal[bone]);
            for (int i = 0; i < 3; ++i) b.r[i] = XMVector3Normalize(b.r[i]);

            const XMFLOAT4X4 entityWorld = t.GetWorldMatrix();
            XMStoreFloat4x4(&out, wm.OffsetMatrix(false) * b * XMLoadFloat4x4(&entityWorld));
            return true;
        }
    }

    void RenderSystem::RenderWeapons(World& world, MeshShader& shader, MeshCache& meshes, SkinnedModelCache& models,
        ID3D11Device* device, ID3D11DeviceContext* context, const DirectX::XMFLOAT4X4& viewProj, const DirectX::XMFLOAT4X4& view)
    {
        using namespace DirectX;
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            auto* wm = slot->GetComponent<WeaponModelComponent>();
            if (!wm) continue;                                              // ほとんどの Entity はここで終わる
            wm->hasMuzzle = false;                                          // 描けたときだけ true にする
            if (!wm->visible || wm->CurrentMesh().empty()) continue;
            auto* sk = slot->GetComponent<SkinnedMeshComponent>();
            auto* t = slot->GetComponent<TransformComponent>();
            if (!sk || !t) continue;
            auto mesh = meshes.GetOrLoad(device, wm->CurrentMesh());
            if (!mesh || !mesh->IsValid()) continue;

            XMFLOAT4X4 w;
            if (sk->firstPerson)        // 一人称：カメラに付ける（カメラのワールド行列 = view の逆行列）
                XMStoreFloat4x4(&w, wm->OffsetMatrix(true) * XMMatrixInverse(nullptr, XMLoadFloat4x4(&view)));
            else if (!WeaponWorldOnBone(*wm, *sk, *t, models, device, w)) continue;

            // 銃口の位置を残す（HUD が弾の線・回復の線の始まりに使う。見た目-3）。
            // 一人称はカメラから見た位置のまま渡す：HUD が描かれるのは次のフレームなので、ワールドで渡すと視点を回したときにずれる
            const XMFLOAT3 tip = MuzzleOf(*mesh);
            const XMMATRIX toMuzzleSpace = sk->firstPerson ? wm->OffsetMatrix(true) : XMLoadFloat4x4(&w);
            XMStoreFloat3(&wm->muzzlePos, XMVector3TransformCoord(XMLoadFloat3(&tip), toMuzzleSpace));
            wm->muzzleInCamera = sk->firstPerson;
            wm->hasMuzzle = true;

            const ShaderComponent* sc = slot->GetComponent<ShaderComponent>();     // キャラと同じ描き方（Toon など）にする
            const ShadingParams shading = sc ? sc->params : ShadingParams{};
            shader.Draw(context, *mesh, w, viewProj, sk->color, shading);
        }
    }


    void RenderSystem::RenderShadowWeapons(World& world, EngineShadowMap& shadow, MeshCache& meshes, SkinnedModelCache& models,
        ID3D11Device* device, ID3D11DeviceContext* context)
    {
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            auto* wm = slot->GetComponent<WeaponModelComponent>();
            if (!wm || !wm->visible || wm->CurrentMesh().empty()) continue;
            auto* sk = slot->GetComponent<SkinnedMeshComponent>();
            auto* t = slot->GetComponent<TransformComponent>();
            if (!sk || !t || sk->firstPerson) continue;                     // カメラに付けた武器は影を落とさない
            auto mesh = meshes.GetOrLoad(device, wm->CurrentMesh());
            DirectX::XMFLOAT4X4 w;
            if (mesh && mesh->IsValid() && WeaponWorldOnBone(*wm, *sk, *t, models, device, w)) shadow.DrawMesh(context, *mesh, w);
        }
    }

} // namespace uel