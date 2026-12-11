#include "Engine/Editor/AIPerceptionInspector.h"
#include "Engine/Components/AIPerceptionComponent.h"

#include <imgui.h>

namespace uel {

    namespace {
        // 直前の部品にマウスを乗せたときの説明
        void Hint(const char* text)
        {
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
        }
    }

    void DrawAIPerceptionFields(AIPerceptionComponent& pc)
    {
        // ---- 見る（Sight。UE の AISenseConfig_Sight）----
        ImGui::TextUnformatted(u8"見る");
        ImGui::DragFloat(u8"見える距離", &pc.sightRadius, 0.5f, 1.0f, 200.0f, "%.1f m");
        ImGui::DragFloat(u8"見失う距離", &pc.loseSightRadius, 0.5f, 1.0f, 200.0f, "%.1f m");
        Hint(u8"見えている相手は、この距離までは見え続ける（見える距離より少し長くして、境目でちらつかないようにする）");
        if (pc.loseSightRadius < pc.sightRadius) pc.loseSightRadius = pc.sightRadius;     // 見失う距離は、見える距離より短くしない
        ImGui::DragFloat(u8"視野の角度", &pc.peripheralAngle, 1.0f, 1.0f, 360.0f, u8"%.0f 度");
        Hint(u8"全体の角度。140 なら正面から左右に 70 度ずつ。360 で全方向");
        ImGui::DragFloat(u8"近くで気づく距離", &pc.nearRadius, 0.1f, 0.0f, 20.0f, "%.1f m");
        Hint(u8"この距離より近い敵には、向きに関係なく気づく（壁の向こうは見えない）");
        ImGui::DragFloat(u8"覚えておく時間", &pc.maxAge, 0.1f, 0.0f, 60.0f, u8"%.1f 秒");
        Hint(u8"見えなくなった・音で知った敵を、この時間は覚えておく。過ぎたら忘れる（撃つ敵の候補からも外れる）");
        ImGui::DragFloat(u8"調べる間隔", &pc.updateInterval, 0.01f, 0.0f, 2.0f, u8"%.2f 秒");
        Hint(u8"見えるかを調べる間隔。短いほど早く気づくが重くなる");
        ImGui::DragInt(u8"1回に調べる線の数", &pc.maxTracesPerUpdate, 0.1f, 1, 32);
        Hint(u8"見えるかを調べる線（弾と同じ線）を、1回に何本まで飛ばすか。多い敵は何回かに分けて調べる");

        // ---- 聞く・攻撃された（AI-8b）----
        ImGui::Separator();
        ImGui::TextUnformatted(u8"聞く・攻撃された");
        ImGui::Checkbox(u8"音で知る", &pc.useHearing);
        Hint(u8"近くの銃声で、撃たれている敵を知る");
        ImGui::DragFloat(u8"聞こえる距離", &pc.hearingRange, 0.5f, 0.0f, 200.0f, "%.1f m");
        Hint(u8"この距離に音の大きさ（銃声は 1）を掛けた距離まで聞こえる。壁でさえぎられない");
        ImGui::Checkbox(u8"攻撃されて知る", &pc.useDamage);
        Hint(u8"殴られたら、殴った敵を知る（後ろにいても）");
    }

} // namespace uel
