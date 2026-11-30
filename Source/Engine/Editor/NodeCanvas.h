#pragma once
#include <imgui.h>

namespace uel {

    // ノードエディタの「キャンバス」の共通部品（AI-7a）。Behavior Tree のエディタが使う。
    // Anim Graph（Animation のセッション）も、あとでこれに移せるように、ノードの種類を知らない形にしてある
    // （CLAUDE.md 11章の引き継ぎ。任意）。
    //
    // できること：方眼の背景、画面を動かす（右ドラッグ・中ドラッグ。LeftDragPans が true なら左ドラッグでも）、
    // ホイールで拡大縮小（マウスの下の点を中心に）、全体が入るように合わせる（FitToBounds）、拡大に合わせた文字。
    //
    // 座標は2種類（Anim Graph と同じ考え方）：
    //   グラフ上の位置 … 箱の位置と大きさ。拡大縮小しても変わらない
    //   画面上の位置   … 画面の点 = キャンバスの左上 + scroll + グラフ上の位置 × zoom
    //
    // 使い方：
    //   canvas.Begin("bt_canvas");                 // 子ウィンドウを開き、背景・パン・ズームを処理する
    //   ImDrawList* dl = canvas.DrawList();
    //   dl->AddRect(canvas.ToScreen(p0), canvas.ToScreen(p1), ...);
    //   if (canvas.Clicked()) { ... canvas.MouseGraph() で当たり判定 ... }
    //   canvas.End();
    // 状態（scroll・zoom など）はこのクラスが持つので、パネルごとに1つ持ち続ける（フレームをまたいで残す）。
    class NodeCanvas {
    public:
        // キャンバスを始める（枠付きの子ウィンドウ）。size が 0 の軸は残り全部
        void Begin(const char* id, ImVec2 size = ImVec2(0.0f, 0.0f));
        void End();

        ImDrawList* DrawList() const { return drawList; }
        ImVec2 ToScreen(ImVec2 graph) const { return ImVec2(origin.x + scroll.x + graph.x * zoom, origin.y + scroll.y + graph.y * zoom); }
        ImVec2 ToGraph(ImVec2 screen) const { return ImVec2((screen.x - origin.x - scroll.x) / zoom, (screen.y - origin.y - scroll.y) / zoom); }
        ImVec2 MouseGraph() const { return ToGraph(ImGui::GetIO().MousePos); }
        float  Zoom() const { return zoom; }

        bool Hovered() const { return hovered; }                // マウスがキャンバスの上にある
        bool Clicked() const { return clicked; }                // このフレームに左ボタンを押した（押した瞬間。箱を選ぶのに使う）
        bool RightClicked() const { return rightClicked; }      // このフレームに右クリックした（右ドラッグで画面を動かしたときは入らない）

        // 全体（グラフ上の min〜max）が入るように合わせる。次の Begin で反映する（大きさが決まってから計算するため）
        void FitToBounds(ImVec2 min, ImVec2 max) { fitMin = min; fitMax = max; fitPending = true; }

        // 拡大に合わせた文字（グラフ上の位置に、グラフ上の大きさで）。大きさは今のフォントの大きさが 1
        void AddText(ImVec2 graphPos, ImU32 col, const char* text, float scale = 1.0f) const;
        static ImVec2 TextSize(const char* text, float scale = 1.0f);      // グラフ上の大きさ（拡大に関係しない）

        bool  leftDragPans = true;      // 左ドラッグでも画面を動かす（箱を動かすエディタでは、箱の上で押したときは false にする）
        float minZoom = 0.3f;
        float maxZoom = 2.0f;
        float gridStep = 32.0f;         // 方眼の間隔（グラフ上の長さ）

    private:
        ImDrawList* drawList = nullptr;
        ImVec2 origin = ImVec2(0.0f, 0.0f);     // キャンバスの左上（画面上）
        ImVec2 size = ImVec2(0.0f, 0.0f);
        ImVec2 scroll = ImVec2(40.0f, 40.0f);   // グラフの原点が、キャンバスの左上からどれだけ離れているか（画面上の長さ）
        float  zoom = 1.0f;
        bool   hovered = false;
        bool   clicked = false;
        bool   rightClicked = false;
        bool   panned = false;          // 今のドラッグで画面を動かした（離したときにクリックとみなさない）
        bool   fitPending = false;
        ImVec2 fitMin = ImVec2(0.0f, 0.0f), fitMax = ImVec2(0.0f, 0.0f);
    };

} // namespace uel
