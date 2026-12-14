#pragma once
// Behavior Tree のエディタ（「Behavior Tree」ウィンドウ）の2つのファイルだけで共有する物（AI-7b-2）。
//   ・BehaviorTreeEditor.cpp … ウィンドウ・上の行・キャンバス（箱を描く・動かす・右クリックのメニュー）
//   ・BTEditorDetails.cpp    … 右の欄（選んだノードの設定・名前・Decorator・Service、Blackboard のキー）
// ほかのファイルからは include しない（入口は BehaviorTreeEditor.h の DrawBehaviorTreePanel だけ）。
// Anim Graph の AnimGraphPanelInternal.h と同じ分け方。
#include "Engine/Editor/NodeCanvas.h"
#include "Engine/Editor/BTEditorDocument.h"
#include "Engine/AI/BehaviorTree.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/AI/UtilityAI.h"
#include "Engine/Scene/EntityId.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace uel {
    class World;

    namespace bteditor {

        // ---- 箱の並べ方（グラフ上の長さ）----
        constexpr float kBoxMinW = 160.0f;
        constexpr float kPadX = 10.0f;
        constexpr float kPadY = 6.0f;
        constexpr float kGapX = 24.0f;      // 兄弟の箱のすき間
        constexpr float kGapY = 64.0f;      // 親と子の段のすき間
        constexpr float kDetailsW = 430.0f; // 右の欄の幅（画面上）
        constexpr float kLabelX = 190.0f;   // 右の欄で、設定の名前の右に値を出す位置（いちばん長い enemyDistanceKey が入る幅）

        const ImU32 kActiveCol = IM_COL32(255, 210, 80, 255);      // 動いているノード（黄色）
        const ImU32 kDimCol = IM_COL32(170, 170, 170, 255);
        const ImU32 kErrorCol = IM_COL32(255, 110, 100, 255);      // 作りかけ（保存できない）

        inline float LineH() { return ImGui::GetFontSize() + 4.0f; }
        ImU32 ResultCol(BTNodeResult r);
        inline const char* NodeTitle(const BTNode& n) { return n.Name().empty() ? n.TypeName() : n.Name().c_str(); }

        struct NodeBox {
            ImVec2 pos = ImVec2(0.0f, 0.0f);    // 左上（グラフ上）
            ImVec2 size = ImVec2(0.0f, 0.0f);
            float  headerH = 0.0f;               // 名前と種類の部分の高さ
            int    parent = -1;                  // 親のノードの番号（根は -1）
            int    order = 0;                    // 親の中で何番目の子か（0 から。実行の順番）
            bool   missingKey = false;           // 空のキーの設定がある（AI-7b-2。赤い枠）
        };
        struct Layout {
            const BehaviorTree* tree = nullptr;  // どの木を並べたか（木が変わったら並べ直す）
            std::vector<NodeBox> boxes;          // ノードの番号（BehaviorTree::NodeAt の順）で引く
            ImVec2 min = ImVec2(0.0f, 0.0f), max = ImVec2(0.0f, 0.0f);
        };

        // ---- パネルの状態（フレームをまたいで残す）----
        struct PanelState {
            BTEditorDocument doc;                   // 開いているファイル（AI-7b。直す・保存・元に戻す）
            std::vector<std::string> files;         // Data/AI の *.bt.json（一覧を開いたときに探す）
            std::string loadError;                  // 開けなかった理由
            std::string editError;                  // 直せなかった理由（使っているキーを消そうとした など）
            std::string message;                    // 「保存しました」など
            bool loaded = false;
            std::string pendingOpen;                // 保存していない変更があるときに、開こうとしたファイル（確かめの窓を出す）
            bool openConfirm = false;
            Layout fileLayout, runLayout;           // ファイルの木・動いている木の並べ方
            int  fileLayoutRev = -1;                // fileLayout を作ったときの doc の Revision（変わったら並べ直す）
            NodeCanvas canvas;
            const BehaviorTree* shownTree = nullptr;    // 今描いている木（変わったら選択を外し、全体を表示する）
            int  selected = -1;                     // 選んでいるノードの番号（-1 = 選んでいない）
            const BTNode* selectedNode = nullptr;   // 選んでいるノード（並べ替えで番号が変わっても、選んだままにするため）
            bool fitRequested = true;
            bool wasPlaying = false;
            EntityId debugAlly;                     // Play 中に見ている AI 仲間
            bool showFile = false;                  // Play 中でもファイルの木を見る
            std::vector<std::pair<EntityId, std::string>> allies;   // Play 中の AI 仲間の一覧（毎フレーム作り直す。数人なので軽い）
            // ドラッグで箱を動かしている途中（AI-7b）
            BTNode* dragNode = nullptr;
            ImVec2  dragOffset = ImVec2(0.0f, 0.0f);    // つかんだ点と箱の左上の差（グラフ上）
            bool    dragging = false;               // 実際に動かし始めた（BeginChange 済み）
            // 右クリックのメニュー（AI-7b-2）
            int     menuNode = -1;                  // メニューを開いたノード（-1 = 何も無い所）
            // 木の形を変える操作（ノード・Decorator・Service を足す／消す、キーを足す／消す）は、次のフレームの初めに行う（AI-7b-2）。
            // 箱の並べ方（Layout）と右の欄は、そのフレームの木の形を前提に描いているので、描いている途中で形を変えないため
            std::function<void()> pending;
        };
        extern PanelState g;

        void Select(int index, const BehaviorTree* tree);
        // 押せないボタン（ImGui 1.80 には BeginDisabled が無いので、薄く描いて押しても何もしない）
        bool ToolButton(const char* label, bool enabled);

        // 木の形を変える操作を、次のフレームの初めに回す
        inline void Defer(std::function<void()> action) { g.pending = std::move(action); }
        // メニューの中身：種類の一覧（BTNodeRegistry）から、ノード（子）・Decorator・Service を足す。nodeIndex は足す先
        void AddElementMenuItems(int nodeIndex, BTElementKind kind);
        // ノードを消す（子も一緒に。次のフレームに）
        void RequestDeleteNode(int nodeIndex);

        // 右の欄（BTEditorDetails.cpp）。editable はファイルの木を直せるとき（動いている木は見るだけ）
        void DrawDetails(World& world, const BehaviorTree* tree, const Layout& L, const BTInstance* inst, const Blackboard* liveBB, bool editable);

    } // namespace bteditor
} // namespace uel
