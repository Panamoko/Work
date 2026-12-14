#pragma once

#include "Engine/Components/WeaponModelComponent.h"     // 「+ コンポーネントを追加」でも使う

struct ID3D11Device;

namespace uel {
    class Entity;

    // Inspector の WeaponModel（手に持つ武器）の欄。見出し・削除ボタンも含めて全部ここで出す。
    // InspectorPanel.cpp が 900 行に近いので、向こうには呼び出しの1行だけを置く。
    // header：InspectorPanel.cpp の ComponentHeader（折りたためる見出し）。ほかの Component と同じ見た目・
    //         「すべて開く／閉じる」にするため、関数ポインタで受け取る
    void DrawWeaponModelSection(Entity& e, ID3D11Device* device, bool (*header)(const char* label, bool* removeClicked));

} // namespace uel
