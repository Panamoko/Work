#pragma once
#include "Engine/Components/Component.h"
#include <string>

namespace uel {
    // Title/Result画面（Play中にViewportへ重ねて描画）
    class ScreenUIComponent : public Component {
    public:
        std::unique_ptr<Component> Clone() const override { return std::make_unique<ScreenUIComponent>(*this); }
        std::string title = "TITLE";
        std::string subtitle;
        std::string buttonText = "START";
        std::string nextScene = "Stage";
        bool        showResult = false;   // ONならGameFlowの結果（CLEAR/GAME OVER・タイム）を表示
        bool        roleSelect = false;   // ONならボタン1つの代わりに、3つのロールのボタンを出す。選んだロールを GameFlow に入れて nextScene へ（1-3b）

        // 2つ目・3つ目のボタン（5-5c。保存する。版 29）。文字と行き先の Scene の両方が入っているボタンだけを、1つ目の右に並べる。
        // 空のままなら今までどおりボタンは1つ。Enter は1つ目のボタン。ロールを選ぶ画面（roleSelect）では使わない
        std::string button2Text;
        std::string button2Scene;
        std::string button3Text;
        std::string button3Scene;
    };
}
