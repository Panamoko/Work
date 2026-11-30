#pragma once
#include "Engine/Editor/GuideOverlay.h"     // OverlayView

namespace uel {
    class World;

    // AI の表示（AI-1。AI Debugger の最初の形。UE の Gameplay Debugger（' キー）に当たる）。
    // Play 中に F3 で出す・消す（最初は消えている。デモの画面には出ない）。
    //   ・画面の右上に「AI DEBUG (F3)」と、AI 仲間（AllyComponent）ごとの表：名前と、Blackboard のキーと値を1行ずつ。
    //     Entity のキーは、相手の名前と距離（キーの色）。頭の上に出すと並んで立つ2人の表が重なるので、決まった場所に出す
    //   ・3D：AI 仲間から、Entity のキーの相手へ、キーの色の線（追う相手 青・狙う敵 橙・回復 緑・起こす 赤）。自分を回復しているときは胸に輪
    //   ・表の下に Behavior Tree（AI-2）：ノードを木の形に字下げして並べ、動いているノードは「> 」と黄色、右に最後の結果
    //     （RUNNING / SUCCESS / FAILURE / ABORTED）。ノードに付いた Decorator は [D]、Service は [S] と次に動くまでの秒数
    // キーは Blackboard の一覧を、ノードは木を順に回して出すので、キーやノードを足せば表示も自動で増える。
    // Play 中に出てくる AI 仲間は Hierarchy で選べない（編集用の World にいない）ので、選ばずに全員を出す
    void DrawAIDebugOverlay(ImDrawList* dl, World& world, const OverlayView& v);

} // namespace uel
