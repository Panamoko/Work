#pragma once

namespace uel {
    class AIPerceptionComponent;

    // Inspector の AIPerception の欄の中身（AI-8d）。見出し・削除ボタンは InspectorPanel.cpp が出し、開いているときにこれを呼ぶ。
    // InspectorPanel.cpp（共通のファイル。900 行に近い）を大きくしないよう、AI の側のファイルに分けた
    // （AI-7c の BehaviorTreeFileField と同じ形）
    void DrawAIPerceptionFields(AIPerceptionComponent& pc);

} // namespace uel
