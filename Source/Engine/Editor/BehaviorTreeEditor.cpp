#include "Engine/Editor/BehaviorTreeEditor.h"
#include "Engine/Editor/NodeCanvas.h"
#include "Engine/AI/BehaviorTree.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/AI/AllyBehavior.h"
#include "Engine/Serialization/BehaviorTreeSerializer.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Config/EngineConfig.h"
#include "Engine/Scene/World.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace uel {
    namespace {

        // ---- 箱の並べ方（グラフ上の長さ）----
        constexpr float kBoxMinW = 160.0f;
        constexpr float kPadX = 10.0f;
        constexpr float kPadY = 6.0f;
        constexpr float kGapX = 24.0f;      // 兄弟の箱のすき間
        constexpr float kGapY = 64.0f;      // 親と子の段のすき間
        constexpr float kDetailsW = 340.0f; // 右の欄の幅（画面上）

        const ImU32 kBodyCol = IM_COL32(44, 47, 54, 255);
        const ImU32 kCompositeCol = IM_COL32(62, 82, 120, 255);    // Selector・Sequence・SimpleParallel の頭
        const ImU32 kTaskCol = IM_COL32(104, 66, 132, 255);        // Task の頭
        const ImU32 kDecoratorCol = IM_COL32(40, 70, 125, 255);    // Decorator の行（UE と同じく青）
        const ImU32 kServiceCol = IM_COL32(36, 98, 66, 255);       // Service の行（UE と同じく緑）
        const ImU32 kTextCol = IM_COL32(240, 240, 240, 255);
        const ImU32 kDimCol = IM_COL32(170, 170, 170, 255);
        const ImU32 kEdgeCol = IM_COL32(150, 150, 150, 200);
        const ImU32 kActiveCol = IM_COL32(255, 210, 80, 255);      // 動いているノード（黄色）
        const ImU32 kSelectCol = IM_COL32(255, 255, 255, 255);
        constexpr float kLabelX = 140.0f;   // 右の欄で、設定の名前の右に値を出す位置

        float LineH() { return ImGui::GetFontSize() + 4.0f; }

        ImU32 ResultCol(BTNodeResult r)
        {
            switch (r) {
            case BTNodeResult::Running: return kActiveCol;
            case BTNodeResult::Success: return IM_COL32(120, 230, 140, 255);
            case BTNodeResult::Failure: return IM_COL32(255, 110, 100, 255);
            case BTNodeResult::Aborted: return IM_COL32(230, 150, 90, 255);
            case BTNodeResult::None:    break;
            }
            return kDimCol;
        }

        const char* AbortText(BTAbortMode m)
        {
            switch (m) {
            case BTAbortMode::None:          return "";
            case BTAbortMode::Self:          return "  [Self]";
            case BTAbortMode::LowerPriority: return "  [Lower]";
            case BTAbortMode::Both:          return "  [Both]";
            }
            return "";
        }

        // 箱の中の文字（大きさを決めるときと描くときで、同じ文字を使う）
        void DecoratorLine(const BTDecorator& d, char* buf, size_t n)
        {
            std::snprintf(buf, n, "[D] %s%s%s", d.IsInversed() ? "NOT " : "", d.Name().empty() ? d.TypeName() : d.Name().c_str(), AbortText(d.AbortMode()));
        }
        void ServiceLine(const BTService& s, char* buf, size_t n)
        {
            std::snprintf(buf, n, "[S] %s  %.2fs", s.Name().empty() ? s.TypeName() : s.Name().c_str(), s.Interval());
        }
        const char* NodeTitle(const BTNode& n) { return n.Name().empty() ? n.TypeName() : n.Name().c_str(); }

        // ---- 自動で並べる（AI-7a。木の形から：上から下へ、子は左から実行の順に）----
        struct NodeBox {
            ImVec2 pos = ImVec2(0.0f, 0.0f);    // 左上（グラフ上）
            ImVec2 size = ImVec2(0.0f, 0.0f);
            float  headerH = 0.0f;               // 名前と種類の部分の高さ
            int    parent = -1;                  // 親のノードの番号（根は -1）
            int    order = 0;                    // 親の中で何番目の子か（0 から。実行の順番）
        };
        struct Layout {
            const BehaviorTree* tree = nullptr;  // どの木を並べたか（木が変わったら並べ直す）
            std::vector<NodeBox> boxes;          // ノードの番号（BehaviorTree::NodeAt の順）で引く
            ImVec2 min = ImVec2(0.0f, 0.0f), max = ImVec2(0.0f, 0.0f);
        };

        float PlaceSubtree(const BTNode& n, Layout& L, const std::vector<float>& subW, float left, float top)
        {
            NodeBox& b = L.boxes[n.Index()];
            const float w = subW[n.Index()];
            b.pos = ImVec2(left + (w - b.size.x) * 0.5f, top);
            float childrenW = 0.0f;
            for (int c = 0; c < n.ChildCount(); ++c) childrenW += subW[n.ChildAt(c).Index()] + (c > 0 ? kGapX : 0.0f);
            float x = left + (w - childrenW) * 0.5f;
            for (int c = 0; c < n.ChildCount(); ++c) {
                const BTNode& ch = n.ChildAt(c);
                PlaceSubtree(ch, L, subW, x, top + b.size.y + kGapY);
                x += subW[ch.Index()] + kGapX;
            }
            return w;
        }

        float SubtreeWidth(const BTNode& n, const Layout& L, std::vector<float>& subW)
        {
            float childrenW = 0.0f;
            for (int c = 0; c < n.ChildCount(); ++c) childrenW += SubtreeWidth(n.ChildAt(c), L, subW) + (c > 0 ? kGapX : 0.0f);
            const float w = (std::max)(L.boxes[n.Index()].size.x, childrenW);
            subW[n.Index()] = w;
            return w;
        }

        void LayoutTree(const BehaviorTree& tree, Layout& L)
        {
            L.tree = &tree;
            L.boxes.assign(tree.NodeCount(), NodeBox{});
            const float lh = LineH();
            char buf[160];
            // 1) 箱の大きさ（中の文字のいちばん長い行に合わせる）と、親・順番
            for (int i = 0; i < tree.NodeCount(); ++i) {
                const BTNode& n = tree.NodeAt(i);
                NodeBox& b = L.boxes[i];
                float w = (std::max)(NodeCanvas::TextSize(NodeTitle(n)).x, NodeCanvas::TextSize(n.TypeName()).x);
                for (int d = 0; d < n.DecoratorCount(); ++d) { DecoratorLine(n.DecoratorAt(d), buf, sizeof(buf)); w = (std::max)(w, NodeCanvas::TextSize(buf).x); }
                for (int s = 0; s < n.ServiceCount(); ++s) { ServiceLine(n.ServiceAt(s), buf, sizeof(buf)); w = (std::max)(w, NodeCanvas::TextSize(buf).x + 64.0f); }  // 64 は「次に動くまでの秒数」を右に出す分
                b.headerH = kPadY * 2.0f + lh * 2.0f;
                b.size = ImVec2((std::max)(kBoxMinW, w + kPadX * 2.0f), b.headerH + lh * static_cast<float>(n.DecoratorCount() + n.ServiceCount()) + (n.DecoratorCount() + n.ServiceCount() > 0 ? kPadY : 0.0f));
                for (int c = 0; c < n.ChildCount(); ++c) {
                    NodeBox& cb = L.boxes[n.ChildAt(c).Index()];
                    cb.parent = i;
                    cb.order = c;
                }
            }
            // 2) 部分木の幅を下から求め、上から置く（親は子の真ん中の上）
            if (!tree.Root()) return;
            std::vector<float> subW(tree.NodeCount(), 0.0f);
            SubtreeWidth(*tree.Root(), L, subW);
            PlaceSubtree(*tree.Root(), L, subW, 0.0f, 0.0f);
            L.min = ImVec2(1e9f, 1e9f);
            L.max = ImVec2(-1e9f, -1e9f);
            for (const NodeBox& b : L.boxes) {
                L.min = ImVec2((std::min)(L.min.x, b.pos.x - 14.0f), (std::min)(L.min.y, b.pos.y - 14.0f));      // 14 は順番の丸の分
                L.max = ImVec2((std::max)(L.max.x, b.pos.x + b.size.x), (std::max)(L.max.y, b.pos.y + b.size.y + 18.0f));   // 18 は結果の文字の分
            }
        }

        // ---- 設定値を読むだけで出す（VisitProperties の一覧をそのまま並べる）----
        class ShowVisitor : public BTPropertyVisitor {
        public:
            explicit ShowVisitor(const Blackboard& bb) : bb(bb) {}
            void Float(const char* name, float& v) override { Row(name); ImGui::Text("%.3g", v); }
            void Int(const char* name, int& v) override { Row(name); ImGui::Text("%d", v); }
            void Bool(const char* name, bool& v) override { Row(name); ImGui::TextUnformatted(v ? "true" : "false"); }
            void Enum(const char* name, int& v, const char* const* names, int count) override
            {
                Row(name);
                ImGui::TextUnformatted((v >= 0 && v < count) ? names[v] : "?");
            }
            void Key(const char* name, BlackboardKey& key, unsigned allowedTypes) override
            {
                (void)allowedTypes;
                Row(name);
                if (key.IsValid() && key.index < bb.KeyCount())
                    ImGui::Text("%s (%s)", bb.KeyName(key.index).c_str(), BlackboardKeyTypeName(bb.KeyType(key.index)));
                else
                    ImGui::TextDisabled("-");
            }
            int count = 0;
        private:
            void Row(const char* name)
            {
                ++count;
                ImGui::TextDisabled("%s", name);
                ImGui::SameLine(kLabelX);
            }
            const Blackboard& bb;
        };

        template <class T> void ShowProps(const T& element, const Blackboard& bb)
        {
            ShowVisitor v(bb);
            const_cast<T&>(element).VisitProperties(v);       // 読むだけ（値は変えない）
            if (v.count == 0) ImGui::TextDisabled(u8"（設定なし）");
        }

        // Blackboard の今の値を1行に（Entity は相手の名前）
        void BlackboardValue(World& world, const Blackboard& bb, int i, char* buf, size_t n)
        {
            const BlackboardKey key = bb.KeyAt(i);
            switch (bb.KeyType(i)) {
            case BlackboardKeyType::Bool:   std::snprintf(buf, n, "%s", bb.GetBool(key) ? "true" : "false"); break;
            case BlackboardKeyType::Int:    std::snprintf(buf, n, "%d", bb.GetInt(key)); break;
            case BlackboardKeyType::Float:  std::snprintf(buf, n, "%.2f", bb.GetFloat(key)); break;
            case BlackboardKeyType::Vector: {
                const DirectX::XMFLOAT3 p = bb.GetVector(key);
                std::snprintf(buf, n, "(%.1f, %.1f, %.1f)", p.x, p.y, p.z);
                break;
            }
            case BlackboardKeyType::Entity: {
                const EntityId id = bb.GetEntity(key);
                const Entity* e = id.IsValid() ? world.Get(id) : nullptr;
                std::snprintf(buf, n, "%s", !id.IsValid() ? "-" : (e ? e->name.c_str() : "(gone)"));
                break;
            }
            }
        }

        // ---- パネルの状態（フレームをまたいで残す）----
        struct PanelState {
            std::string path;                       // 開いているファイル
            std::vector<std::string> files;         // Data/AI の *.bt.json（一覧を開いたときに探す）
            std::shared_ptr<BehaviorTree> fileTree; // 開いているファイルの木
            std::string loadError;
            bool loaded = false;
            Layout fileLayout, runLayout;           // ファイルの木・動いている木の並べ方
            NodeCanvas canvas;
            const BehaviorTree* shownTree = nullptr;    // 今描いている木（変わったら選択を外し、全体を表示する）
            int  selected = -1;                     // 選んでいるノードの番号（-1 = 選んでいない）
            bool fitRequested = true;
            bool wasPlaying = false;
            EntityId debugAlly;                     // Play 中に見ている AI 仲間
            bool showFile = false;                  // Play 中でもファイルの木を見る
            std::vector<std::pair<EntityId, std::string>> allies;   // Play 中の AI 仲間の一覧（毎フレーム作り直す。数人なので軽い）
        };
        PanelState g;

        void LoadFile()
        {
            RegisterAllyBTNodes(GetBTNodeRegistry());       // AI 仲間のノードの種類（2回呼んでもよい）
            if (g.path.empty()) g.path = BehaviorTreePathFromName(kAllyBehaviorTreeName);
            std::string err;
            g.fileTree = LoadBehaviorTree(g.path, &err);
            g.loadError = g.fileTree ? std::string() : err;
            g.fileLayout = Layout{};
            g.loaded = true;
        }

        void ScanFiles()
        {
            g.files.clear();
            std::error_code ec;
            const std::filesystem::path dir = std::filesystem::path(kAssetRoot) / "AI";
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                const std::string name = entry.path().filename().string();
                if (name.size() > 8 && name.compare(name.size() - 8, 8, ".bt.json") == 0)
                    g.files.push_back((dir / name).generic_string());
            }
            std::sort(g.files.begin(), g.files.end());
        }

        // ---- キャンバスに木を描く ----
        void DrawTree(const BehaviorTree& tree, const Layout& L, const BTInstance* inst)
        {
            NodeCanvas& cv = g.canvas;
            ImDrawList* dl = cv.DrawList();
            const float z = cv.Zoom();
            const float lh = LineH();
            char buf[192];

            // 線（親の下の真ん中 → 子の上の真ん中）。動いている子への線は黄色
            for (int i = 0; i < tree.NodeCount(); ++i) {
                const BTNode& n = tree.NodeAt(i);
                const NodeBox& pb = L.boxes[i];
                for (int c = 0; c < n.ChildCount(); ++c) {
                    const int ci = n.ChildAt(c).Index();
                    const NodeBox& cb = L.boxes[ci];
                    const ImVec2 p0 = cv.ToScreen(ImVec2(pb.pos.x + pb.size.x * 0.5f, pb.pos.y + pb.size.y));
                    const ImVec2 p1 = cv.ToScreen(ImVec2(cb.pos.x + cb.size.x * 0.5f, cb.pos.y));
                    const float bend = kGapY * 0.5f * z;
                    const bool active = inst && inst->IsNodeActive(ci);
                    dl->AddBezierCurve(p0, ImVec2(p0.x, p0.y + bend), ImVec2(p1.x, p1.y - bend), p1,
                        active ? kActiveCol : kEdgeCol, (active ? 3.0f : 1.5f) * (std::max)(z, 0.6f));
                }
            }

            // 箱
            for (int i = 0; i < tree.NodeCount(); ++i) {
                const BTNode& n = tree.NodeAt(i);
                const NodeBox& b = L.boxes[i];
                const ImVec2 a = cv.ToScreen(b.pos);
                const ImVec2 e = cv.ToScreen(ImVec2(b.pos.x + b.size.x, b.pos.y + b.size.y));
                const bool composite = n.ChildCount() > 0 || dynamic_cast<const BTComposite*>(&n) != nullptr;
                const float r = 5.0f * z;

                dl->AddRectFilled(a, e, kBodyCol, r);
                dl->AddRectFilled(a, cv.ToScreen(ImVec2(b.pos.x + b.size.x, b.pos.y + b.headerH)), composite ? kCompositeCol : kTaskCol, r,
                    ImDrawCornerFlags_Top);
                cv.AddText(ImVec2(b.pos.x + kPadX, b.pos.y + kPadY), kTextCol, NodeTitle(n));
                cv.AddText(ImVec2(b.pos.x + kPadX, b.pos.y + kPadY + lh), kDimCol, n.TypeName());

                // Decorator（青）と Service（緑）の行
                float y = b.pos.y + b.headerH;
                for (int d = 0; d < n.DecoratorCount(); ++d) {
                    dl->AddRectFilled(cv.ToScreen(ImVec2(b.pos.x + 3.0f, y + 1.0f)), cv.ToScreen(ImVec2(b.pos.x + b.size.x - 3.0f, y + lh - 1.0f)), kDecoratorCol, 3.0f * z);
                    DecoratorLine(n.DecoratorAt(d), buf, sizeof(buf));
                    cv.AddText(ImVec2(b.pos.x + kPadX, y + 2.0f), kTextCol, buf);
                    y += lh;
                }
                for (int s = 0; s < n.ServiceCount(); ++s) {
                    const BTService& svc = n.ServiceAt(s);
                    dl->AddRectFilled(cv.ToScreen(ImVec2(b.pos.x + 3.0f, y + 1.0f)), cv.ToScreen(ImVec2(b.pos.x + b.size.x - 3.0f, y + lh - 1.0f)), kServiceCol, 3.0f * z);
                    ServiceLine(svc, buf, sizeof(buf));
                    cv.AddText(ImVec2(b.pos.x + kPadX, y + 2.0f), kTextCol, buf);
                    if (inst && inst->IsNodeActive(i)) {        // 動いている間は、次に動くまでの秒数
                        std::snprintf(buf, sizeof(buf), "%.2f", inst->ServiceTimeLeft(svc.Index()));
                        const ImVec2 ts = NodeCanvas::TextSize(buf);
                        cv.AddText(ImVec2(b.pos.x + b.size.x - kPadX - ts.x, y + 2.0f), kActiveCol, buf);
                    }
                    y += lh;
                }

                // 枠：動いている＝黄色（太）、選んでいる＝白、ほか＝黒
                const bool active = inst && inst->IsNodeActive(i);
                if (active) dl->AddRect(a, e, kActiveCol, r, ImDrawCornerFlags_All, 3.0f * (std::max)(z, 0.6f));
                if (i == g.selected) dl->AddRect(ImVec2(a.x - 3.0f, a.y - 3.0f), ImVec2(e.x + 3.0f, e.y + 3.0f), kSelectCol, r, ImDrawCornerFlags_All, 1.5f);
                if (!active && i != g.selected) dl->AddRect(a, e, IM_COL32(0, 0, 0, 160), r);

                // 実行の順番（親の中で何番目か）。左上の丸
                if (b.parent >= 0) {
                    const ImVec2 c = cv.ToScreen(b.pos);
                    dl->AddCircleFilled(c, 10.0f * z, IM_COL32(20, 20, 24, 255));
                    dl->AddCircle(c, 10.0f * z, kDimCol, 0, 1.0f);
                    std::snprintf(buf, sizeof(buf), "%d", b.order + 1);
                    const ImVec2 ts = NodeCanvas::TextSize(buf, 0.8f);
                    cv.AddText(ImVec2(b.pos.x - ts.x * 0.5f, b.pos.y - ts.y * 0.5f), kTextCol, buf, 0.8f);
                }

                // 最後の結果（Play 中に AI を見ているとき）。箱の右下の下
                if (inst) {
                    const BTNodeResult res = inst->LastResult(i);
                    if (res != BTNodeResult::None) {
                        const char* t = BTNodeResultName(res);
                        const ImVec2 ts = NodeCanvas::TextSize(t, 0.75f);
                        cv.AddText(ImVec2(b.pos.x + b.size.x - ts.x, b.pos.y + b.size.y + 2.0f), ResultCol(res), t, 0.75f);
                    }
                }
            }
        }

        // ---- 右の欄 ----
        void DrawDetails(World& world, const BehaviorTree* tree, const Layout& L, const BTInstance* inst, const Blackboard* liveBB)
        {
            if (!tree) { ImGui::TextDisabled(u8"木がありません"); return; }
            const Blackboard& bb = tree->BlackboardTemplate();
            char buf[192];

            if (g.selected < 0 || g.selected >= tree->NodeCount()) {
                // 何も選んでいない：木の情報と Blackboard
                ImGui::Text(u8"木：%s", tree->Name().c_str());
                ImGui::TextDisabled("%s", tree->SourcePath().empty() ? u8"（C++ の既定の木）" : tree->SourcePath().c_str());
                ImGui::Text(u8"ノード %d 個・Service %d 個", tree->NodeCount(), tree->ServiceCount());
                ImGui::TextDisabled(u8"箱をクリックすると、設定が出ます");
                ImGui::Separator();
                ImGui::TextUnformatted(liveBB ? u8"Blackboard（今の値）" : u8"Blackboard のキー");
                float labelW = 0.0f;        // 値の列は、いちばん長いキーの名前の右から
                for (int i = 0; i < bb.KeyCount(); ++i) labelW = (std::max)(labelW, ImGui::CalcTextSize(bb.KeyName(i).c_str()).x);
                for (int i = 0; i < bb.KeyCount(); ++i) {
                    ImGui::TextDisabled("%s", bb.KeyName(i).c_str());
                    ImGui::SameLine(labelW + 24.0f);
                    if (liveBB && i < liveBB->KeyCount()) {
                        BlackboardValue(world, *liveBB, i, buf, sizeof(buf));
                        ImGui::TextUnformatted(buf);
                    }
                    else {
                        ImGui::TextUnformatted(BlackboardKeyTypeName(bb.KeyType(i)));
                    }
                }
                return;
            }

            const BTNode& n = tree->NodeAt(g.selected);
            const NodeBox& b = L.boxes[g.selected];
            ImGui::Text("%s", NodeTitle(n));
            ImGui::TextDisabled("%s", n.TypeName());
            if (const BTNodeTypeInfo* info = GetBTNodeRegistry().Find(n.TypeName()))
                if (!info->description.empty()) ImGui::TextWrapped("%s", info->description.c_str());
            if (b.parent >= 0) ImGui::Text(u8"親の中の順番：%d 番目", b.order + 1);
            if (inst) {
                const BTNodeResult res = inst->LastResult(g.selected);
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ResultCol(res)), u8"状態：%s%s", inst->IsNodeActive(g.selected) ? u8"動いている  " : "",
                    BTNodeResultName(res));
            }

            ImGui::Separator();
            ImGui::TextUnformatted(u8"設定");
            ShowProps(n, bb);

            for (int d = 0; d < n.DecoratorCount(); ++d) {
                const BTDecorator& dec = n.DecoratorAt(d);
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.55f, 0.75f, 1.0f, 1.0f), "[D] %s", dec.Name().empty() ? dec.TypeName() : dec.Name().c_str());
                ImGui::TextDisabled("%s", dec.TypeName());
                ImGui::TextDisabled("abort");   ImGui::SameLine(kLabelX); ImGui::TextUnformatted(BTAbortModeName(dec.AbortMode()));
                ImGui::TextDisabled("inverse"); ImGui::SameLine(kLabelX); ImGui::TextUnformatted(dec.IsInversed() ? "true" : "false");
                ShowProps(dec, bb);
            }
            for (int s = 0; s < n.ServiceCount(); ++s) {
                const BTService& svc = n.ServiceAt(s);
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.6f, 1.0f), "[S] %s", svc.Name().empty() ? svc.TypeName() : svc.Name().c_str());
                ImGui::TextDisabled("%s", svc.TypeName());
                ImGui::TextDisabled("interval"); ImGui::SameLine(kLabelX); ImGui::Text(u8"%.2f 秒", svc.Interval());
                if (inst && inst->IsNodeActive(g.selected)) {
                    ImGui::TextDisabled(u8"次まで"); ImGui::SameLine(kLabelX); ImGui::Text(u8"%.2f 秒", inst->ServiceTimeLeft(svc.Index()));
                }
                ShowProps(svc, bb);
            }
        }

    } // namespace

    void DrawBehaviorTreePanel(World& world, bool playing)
    {
        ImGui::SetNextWindowSize(ImVec2(1280.0f, 720.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Behavior Tree")) { ImGui::End(); return; }
        if (!g.loaded) LoadFile();

        // Play を始めた・止めた：見る AI を選び直す（Play 用の World は Play のたびに作り直される）
        if (playing != g.wasPlaying) {
            g.wasPlaying = playing;
            g.debugAlly = EntityId{};
            g.showFile = false;
        }

        // ---- 上の行：ファイル ----
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(u8"ファイル");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::BeginCombo("##bt_file", g.path.c_str())) {
            if (ImGui::IsWindowAppearing()) ScanFiles();        // 開いたときだけ探す（毎フレームはフォルダを見ない）
            for (const std::string& f : g.files)
                if (ImGui::Selectable(f.c_str(), f == g.path)) { g.path = f; LoadFile(); }
            if (g.files.empty()) ImGui::TextDisabled(u8"Data/AI に .bt.json がありません");
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"読み直す")) LoadFile();
        ImGui::SameLine();
        if (ImGui::Button(u8"全体を表示（F）")) g.fitRequested = true;

        // ---- Play 中：どの AI 仲間を見るか ----
        const BTInstance* inst = nullptr;
        const Blackboard* liveBB = nullptr;
        const BehaviorTree* shown = g.fileTree.get();
        if (playing) {
            g.allies.clear();
            for (const auto& slot : world.Slots())
                if (slot && slot->GetComponent<AllyComponent>()) g.allies.emplace_back(slot->id, slot->name);
            if (!g.showFile && !world.Get(g.debugAlly) && !g.allies.empty()) g.debugAlly = g.allies.front().first;   // 初めは1人目

            ImGui::SameLine();
            ImGui::TextUnformatted(u8"表示");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(200.0f);
            const Entity* cur = g.showFile ? nullptr : world.Get(g.debugAlly);
            if (ImGui::BeginCombo("##bt_debug", cur ? cur->name.c_str() : u8"ファイルの木")) {
                if (ImGui::Selectable(u8"ファイルの木", g.showFile)) g.showFile = true;
                for (const auto& a : g.allies)
                    if (ImGui::Selectable(a.second.c_str(), !g.showFile && a.first == g.debugAlly)) { g.showFile = false; g.debugAlly = a.first; }
                ImGui::EndCombo();
            }
            if (!g.showFile) {
                if (Entity* e = world.Get(g.debugAlly))
                    if (AllyComponent* al = e->GetComponent<AllyComponent>())
                        if (al->GetBehavior().Tree()) {
                            inst = &al->GetBehavior();
                            liveBB = &al->GetBlackboard();
                            shown = inst->Tree();
                        }
            }
        }

        // ---- 状態の行 ----
        if (inst) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kActiveCol), u8"動いている木：%s（%s）　黄色＝今動いているノード", shown->Name().c_str(),
                shown->SourcePath().empty() ? u8"C++ の既定の木" : shown->SourcePath().c_str());
            if (!inst->IsRunning()) {       // 戦闘不能の間、木は止まっている（AllyComponent が Stop する）
                ImGui::SameLine();
                ImGui::TextDisabled(u8"　木は止まっています（戦闘不能）");
            }
        }
        else if (!g.loadError.empty() && shown == g.fileTree.get()) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 110, 100, 255));
            ImGui::TextWrapped(u8"読めません：%s", g.loadError.c_str());
            ImGui::PopStyleColor();
        }
        else if (playing && g.allies.empty()) {
            ImGui::TextDisabled(u8"AI 仲間がいません（ファイルの木を出しています）");
        }
        else {
            ImGui::TextDisabled(u8"木の形から自動で並べています（手で動かして保存するのは次の段階）。右ドラッグ・左ドラッグで動かす、ホイールで拡大縮小");
        }

        // 描く木が変わったら、並べ直して全体を表示する
        Layout& L = inst ? g.runLayout : g.fileLayout;
        if (shown && (L.tree != shown || static_cast<int>(L.boxes.size()) != shown->NodeCount())) { LayoutTree(*shown, L); g.fitRequested = true; }
        if (shown != g.shownTree) { g.shownTree = shown; g.selected = -1; g.fitRequested = true; }

        // ---- 左：キャンバス ----
        const float availW = ImGui::GetContentRegionAvail().x;
        const float canvasW = (std::max)(120.0f, availW - kDetailsW - ImGui::GetStyle().ItemSpacing.x);
        if (g.fitRequested && shown) { g.canvas.FitToBounds(L.min, L.max); g.fitRequested = false; }
        g.canvas.Begin("bt_canvas", ImVec2(canvasW, 0.0f));
        if (shown && shown->Root()) {
            DrawTree(*shown, L, inst);
            if (g.canvas.Clicked()) {           // 箱を選ぶ（何も無い所なら選択を外す）
                const ImVec2 m = g.canvas.MouseGraph();
                g.selected = -1;
                for (int i = 0; i < shown->NodeCount(); ++i) {
                    const NodeBox& b = L.boxes[i];
                    if (m.x >= b.pos.x && m.x <= b.pos.x + b.size.x && m.y >= b.pos.y && m.y <= b.pos.y + b.size.y) { g.selected = i; break; }
                }
            }
            if (g.canvas.Hovered() && ImGui::IsKeyPressed('F', false)) g.fitRequested = true;
        }
        g.canvas.End();

        // ---- 右：選んだノードの設定 ----
        ImGui::SameLine();
        ImGui::BeginChild("bt_details", ImVec2(0.0f, 0.0f), true);
        DrawDetails(world, shown, L, inst, liveBB);
        ImGui::EndChild();

        ImGui::End();
    }

} // namespace uel
