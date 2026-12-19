#pragma once
struct ID3D11Device;
namespace uel {
    class World; class Entity; class MeshCache; struct InputState; class NavigationData; struct GameFlow;
    struct GameContext {
        World& world;
        Entity& self;
        MeshCache& meshCache;
        ID3D11Device* device;
        float         dt;
        const InputState& input;
        NavigationData* nav = nullptr;   // 経路探索（NAV-0 から共通の入口。中身は今は EngineNavGrid）
        GameFlow* flow = nullptr;   // ★Scene遷移・結果
    };
}