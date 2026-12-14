#pragma once
#include <DirectXMath.h>


struct ID3D11Device;
struct ID3D11DeviceContext;
namespace uel {
    class World; 
    class MeshShader; 
    class Mesh; 
    class MeshCache; 
    class EngineShadowMap;
    class SkinnedMeshShader;   
    class SkinnedModelCache;  

    class RenderSystem {
    public:
        static void Render(World& world, MeshShader& shader, const Mesh& fallbackMesh,
            MeshCache& cache, ID3D11Device* device,
            ID3D11DeviceContext* context, const DirectX::XMFLOAT4X4& viewProj);
        static void RenderShadow(World& world, EngineShadowMap& shadow, const Mesh& fallbackMesh,
            MeshCache& cache, ID3D11Device* device, ID3D11DeviceContext* context);
        static void RenderSkinned(World& world, SkinnedMeshShader& shader, SkinnedModelCache& cache,
            ID3D11Device* device, ID3D11DeviceContext* context, const DirectX::XMFLOAT4X4& viewProj);   // ★追加
        static void RenderShadowSkinned(World& world, EngineShadowMap& shadow, SkinnedModelCache& cache,
            ID3D11Device* device, ID3D11DeviceContext* context);
        // 手に持つ武器（WeaponModelComponent）。骨の今の姿勢は AnimationSystem が SkinnedMeshComponent::boneGlobal に入れたものを使う。
// 一人称のキャラの武器はカメラに付けるので、view（カメラの行列）も受け取る
        static void RenderWeapons(World& world, MeshShader& shader, MeshCache& meshes, SkinnedModelCache& models,
            ID3D11Device* device, ID3D11DeviceContext* context, const DirectX::XMFLOAT4X4& viewProj, const DirectX::XMFLOAT4X4& view);
        static void RenderShadowWeapons(World& world, EngineShadowMap& shadow, MeshCache& meshes, SkinnedModelCache& models,
            ID3D11Device* device, ID3D11DeviceContext* context);


    };


} // namespace uel