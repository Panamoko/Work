#include "Engine/Editor/BehaviorTreeEditor.h"
#include "Engine/Editor/BehaviorTreeEditorInternal.h"
#include "Engine/AI/AllyBehavior.h"
#include "Engine/Serialization/BehaviorTreeSerializer.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Config/EngineConfig.h"
#include "Engine/Scene/World.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace uel {
    namespace bteditor {

        PanelState g;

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

        void Select(int index, const BehaviorTree* tree)
        {
            g.selected = index;
            g.selectedNode = (tree && index >= 0 && index < tree->NodeCount()) ? &tree->NodeAt(index) : nullptr;
        }

        bool ToolButton(const char* label, bool enabled)
        {
            if (!enabled) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.4f);
            const bool pressed = ImGui::Button(label);
            if (!enabled) ImGui::PopStyleVar();
            return pressed && enabled;
        }

    } // namespace bteditor

    using namespace bteditor;

    namespace {

        const ImU32 kBodyCol = IM_COL32(44, 47, 54, 255);
        const ImU32 kCompositeCol = IM_COL32(62, 82, 120, 255);    // Selector・Sequence・SimpleParallel の頭
        const ImU32 kTaskCol = IM_COL32(104, 66, 132, 255);        // Task の頭
        const ImU32 kDecoratorCol = IM_COL32(40, 70, 125, 255);    // Decorator の行（UE と同じく青）
        const ImU32 kServiceCol = IM_COL32(36, 98, 66, 255);       // Service の行（UE と同じく緑）
        const ImU32 kTextCol = IM_COL32(240, 240, 240, 255);
        const ImU32 kEdgeCol = IM_COL32(150, 150, 150, 200);
        const ImU32 kSelectCol = IM_COL32(255, 255, 255, 255);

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

        // 空のキーの設定があるか（AI-7b-2。箱を赤くする。保存できない理由の1つ）
        class MissingKeyVisitor : public BTPropertyVisitor {
        public:
            void Float(const char*, float&) override {}
            void Int(const char*, int&) override {}
            void Bool(const char*, bool&) override {}
            void Enum(const char*, int&, const char* const*, int) override {}
            void Key(const char*, BlackboardKey& key, unsigned) override { if (!key.IsValid()) missing = true; }
            bool missing = false;
        };
        bool HasMissingKey(const BTNode& n)
        {
            MissingKeyVisitor v;
            BTNode& e = const_cast<BTNode&>(n);       // 読むだけ
            e.VisitProperties(v);
            for (int i = 0; i < n.DecoratorCount(); ++i) e.EditDecoratorAt(i).VisitProperties(v);
            for (int i = 0; i < n.ServiceCount(); ++i) e.EditServiceAt(i).VisitProperties(v);
            return v.missing;
        }

        // ---- 箱の並べ方（AI-7a の自動配置。木の形から：上から下へ、子は左から実行の順に。AI-7b から、ファイルの位置があればそれを使う）----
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

        // 箱の大きさと位置を決める。位置は、ノードにエディタ上の位置があればそれ（AI-7b。ファイルの版 2）、無ければ木の形から自動で。
        // useEditorPos が false なら全部を自動で（「自動で並べる」）
        void LayoutTree(const BehaviorTree& tree, Layout& L, bool useEditorPos = true)
        {
            L.tree = &tree;
            L.boxes.assign(tree.NodeCount(), NodeBox{});
            L.min = L.max = ImVec2(0.0f, 0.0f);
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
                b.missingKey = HasMissingKey(n);
                for (int c = 0; c < n.ChildCount(); ++c) {
                    NodeBox& cb = L.boxes[n.ChildAt(c).Index()];
                    cb.parent = i;
                    cb.order = c;
                }
            }
            // 2) 部分木の幅を下から求め、上から置く（親は子の真ん中の上）
            if (!tree.Root() || tree.NodeCount() == 0) return;
            std::vector<float> subW(tree.NodeCount(), 0.0f);
            SubtreeWidth(*tree.Root(), L, subW);
            PlaceSubtree(*tree.Root(), L, subW, 0.0f, 0.0f);
            if (useEditorPos) {
                for (int i = 0; i < tree.NodeCount(); ++i) {
                    const BTNode& n = tree.NodeAt(i);
                    if (n.HasEditorPos()) L.boxes[i].pos = ImVec2(n.EditorX(), n.EditorY());
                }
            }
            L.min = ImVec2(1e9f, 1e9f);
            L.max = ImVec2(-1e9f, -1e9f);
            for (const NodeBox& b : L.boxes) {
                L.min = ImVec2((std::min)(L.min.x, b.pos.x - 14.0f), (std::min)(L.min.y, b.pos.y - 14.0f));      // 14 は順番の丸の分
                L.max = ImVec2((std::max)(L.max.x, b.pos.x + b.size.x), (std::max)(L.max.y, b.pos.y + b.size.y + 18.0f));   // 18 は結果の文字の分
            }
        }

        // 開く（AI-7b：ファイルの位置が無い箱には、自動で並べた位置を入れる。これは「変更」にしない）
        void OpenFile(const std::string& path)
        {
            RegisterAllyBTNodes(GetBTNodeRegistry());       // AI 仲間のノードの種類（2回呼んでもよい）
            // AI 仲間のノードを使う木は、AllyComponent が使うキーも要る（ゲームが読むときと同じ確かめ。AI-7b-2）。
            // AI-7c から AI ごとにどのファイルでも選べるので、ファイルの名前ではなく、中のノードの種類で決める
            g.doc.SetExtraCheck([](const BehaviorTree& t, std::string* why) { return !UsesAllyNodes(t) || CheckAllyTree(t, why); });
            std::string err;
            g.loaded = true;
            g.editError.clear();
            g.message.clear();
            g.pending = nullptr;
            if (!g.doc.Open(path, &err)) { g.loadError = err; return; }
            g.loadError.clear();
            BehaviorTree& tree = *g.doc.Tree();
            bool missing = false;
            for (int i = 0; i < tree.NodeCount(); ++i) missing = missing || !tree.NodeAt(i).HasEditorPos();
            if (missing) {
                Layout auto_;
                LayoutTree(tree, auto_, true);      // 位置のある箱はそのまま、無い箱だけ自動の位置
                for (int i = 0; i < tree.NodeCount(); ++i)
                    if (!tree.NodeAt(i).HasEditorPos()) tree.EditNodeAt(i).SetEditorPos(auto_.boxes[i].pos.x, auto_.boxes[i].pos.y);
                g.doc.MarkSaved();
            }
            Select(-1, nullptr);
            g.fitRequested = true;
        }

        // ほかのファイルを開く・読み直す。保存していない変更があれば、先に確かめる
        void RequestOpen(const std::string& path)
        {
            if (g.doc.IsDirty()) { g.pendingOpen = path; g.openConfirm = true; return; }
            OpenFile(path);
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

        // Data/AI/<名前>.bt.json なら名前だけ（"Ally"）、それ以外はパスのまま（AllyComponent に入れる値。AI-7c）
        std::string TreeNameFromPath(const std::string& path)
        {
            std::string name = std::filesystem::path(path).filename().string();
            if (name.size() > 8 && name.compare(name.size() - 8, 8, ".bt.json") == 0) name.resize(name.size() - 8);
            return (BehaviorTreePathFromName(name) == path) ? name : path;
        }

        // 別名で保存（AI-7c）：名前は英数字と _ - だけ（パスに使うので）。同じ名前のファイルがあれば断る
        bool SaveAsName(const std::string& name, std::string& error)
        {
            if (name.empty()) { error = u8"名前が空です"; return false; }
            for (char c : name)
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) { error = u8"名前に使えるのは英数字と _ - だけです"; return false; }
            const std::string path = BehaviorTreePathFromName(name);
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) { error = u8"同じ名前のファイルがあります：" + path; return false; }
            if (!g.doc.SaveAs(path, name, &error)) return false;
            g.message = u8"「" + path + u8"」に保存しました（Inspector の AllyComponent で選べます）";
            return true;
        }

        // 新しい子の位置：親の下の段の、今の子のいちばん右の隣（左右の位置で順番が決まるので、最後の子になる）
        ImVec2 NewChildPos(int parent)
        {
            const Layout& L = g.fileLayout;
            if (parent < 0 || parent >= static_cast<int>(L.boxes.size())) return ImVec2(0.0f, 0.0f);
            const NodeBox& pb = L.boxes[parent];
            float right = -1e9f;
            for (const NodeBox& b : L.boxes) if (b.parent == parent) right = (std::max)(right, b.pos.x + b.size.x);
            const float x = (right > -1e9f) ? right + kGapX : pb.pos.x;
            return ImVec2(std::round(x), std::round(pb.pos.y + pb.size.y + kGapY));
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

            // 箱。選んでいる箱（動かしている箱）は最後に描いて、ほかの箱の上に出す
            auto drawBox = [&](int i) {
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

                // 枠：動いている＝黄色（太）、空のキーがある＝赤、選んでいる＝白、ほか＝黒
                const bool active = inst && inst->IsNodeActive(i);
                if (active) dl->AddRect(a, e, kActiveCol, r, ImDrawCornerFlags_All, 3.0f * (std::max)(z, 0.6f));
                else if (b.missingKey) dl->AddRect(a, e, kErrorCol, r, ImDrawCornerFlags_All, 2.0f * (std::max)(z, 0.6f));
                if (i == g.selected) dl->AddRect(ImVec2(a.x - 3.0f, a.y - 3.0f), ImVec2(e.x + 3.0f, e.y + 3.0f), kSelectCol, r, ImDrawCornerFlags_All, 1.5f);
                if (!active && !b.missingKey && i != g.selected) dl->AddRect(a, e, IM_COL32(0, 0, 0, 160), r);

                // 実行の順番（親の中で何番目か）。左上の丸
                if (b.parent >= 0) {
                    const ImVec2 c = cv.ToScreen(b.pos);
                    dl->AddCircleFilled(c, 10.0f * z, IM_COL32(20, 20, 24, 255));
                    dl->AddCircle(c, 10.0f * z, kDimCol, 0, 1.0f);
                    std::snprintf(buf, sizeof(buf), "%d", b.order + 1);
                    const ImVec2 ts = NodeCanvas::TextSize(buf, 0.8f);
                    cv.AddText(ImVec2(b.pos.x - ts.x * 0.5f, b.pos.y - ts.y * 0.5f), kTextCol, buf, 0.8f);
                }

                // 点数（AI-9b）：UtilitySelector の子は、箱の上の右に点数と棒。
                // Play 中に AI を見ているときは AI が出した点数（そのフレームに使った子は黄色）、ファイルの木では材料が全部 Constant のときだけ（灰色）
                UtilityChildView uv;
                if (UtilityChildScore(tree, inst, i, uv)) {
                    const float barW = 56.0f, barH = 6.0f;
                    const float right = b.pos.x + b.size.x, top = b.pos.y - 10.0f;
                    ImU32 col = uv.live ? IM_COL32(120, 200, 255, 255) : IM_COL32(150, 150, 165, 255);
                    if (uv.live && uv.picked) col = kActiveCol;
                    if (uv.live && !uv.fresh) col = (col & 0x00FFFFFF) | 0x80000000u;   // 木が止まっている間は薄く
                    dl->AddRectFilled(cv.ToScreen(ImVec2(right - barW, top)), cv.ToScreen(ImVec2(right, top + barH)), IM_COL32(20, 20, 24, 255), 2.0f * z);
                    dl->AddRectFilled(cv.ToScreen(ImVec2(right - barW, top)), cv.ToScreen(ImVec2(right - barW + barW * uv.score, top + barH)), col, 2.0f * z);
                    std::snprintf(buf, sizeof(buf), "%.2f", uv.score);
                    const ImVec2 ts = NodeCanvas::TextSize(buf, 0.8f);
                    cv.AddText(ImVec2(right - barW - 4.0f - ts.x, top + barH * 0.5f - ts.y * 0.5f), col, buf, 0.8f);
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
                };
            for (int i = 0; i < tree.NodeCount(); ++i) if (i != g.selected) drawBox(i);
            if (g.selected >= 0 && g.selected < tree.NodeCount()) drawBox(g.selected);
        }

        // ---- 右クリックのメニュー（AI-7b-2）----
        void DrawCanvasMenus(const BehaviorTree& tree)
        {
            if (ImGui::BeginPopup("bt_node_menu")) {
                const int i = g.menuNode;
                if (i >= 0 && i < tree.NodeCount()) {
                    const BTNode& n = tree.NodeAt(i);
                    ImGui::TextDisabled("%s (%s)", NodeTitle(n), n.TypeName());
                    ImGui::Separator();
                    if (dynamic_cast<const BTComposite*>(&n) && ImGui::BeginMenu(u8"子ノードを足す")) { AddElementMenuItems(i, BTElementKind::Node); ImGui::EndMenu(); }
                    if (ImGui::BeginMenu(u8"Decorator を足す")) { AddElementMenuItems(i, BTElementKind::Decorator); ImGui::EndMenu(); }
                    if (ImGui::BeginMenu(u8"Service を足す")) { AddElementMenuItems(i, BTElementKind::Service); ImGui::EndMenu(); }
                    ImGui::Separator();
                    if (ImGui::MenuItem(u8"消す（子も一緒に）", "Delete")) RequestDeleteNode(i);
                }
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopup("bt_bg_menu")) {
                if (!tree.Root()) {
                    if (ImGui::BeginMenu(u8"根を作る")) { AddElementMenuItems(-1, BTElementKind::Node); ImGui::EndMenu(); }
                }
                else {
                    ImGui::TextDisabled(u8"箱を右クリックすると、足す・消すが出ます");
                }
                if (ImGui::MenuItem(u8"全体を表示", "F")) g.fitRequested = true;
                ImGui::EndPopup();
            }
        }

    } // namespace

    namespace bteditor {

        // 種類の一覧（BTNodeRegistry）をメニューに並べる。子ノードは、子を持てる種類 → Task の順。マウスを乗せると説明
        void AddElementMenuItems(int nodeIndex, BTElementKind kind)
        {
            const std::vector<BTNodeTypeInfo>& types = GetBTNodeRegistry().Types();
            for (int pass = 0; pass < 2; ++pass) {
                if (kind != BTElementKind::Node && pass == 1) break;
                if (kind == BTElementKind::Node && pass == 1) ImGui::Separator();
                for (const BTNodeTypeInfo& t : types) {
                    if (t.kind != kind) continue;
                    if (kind == BTElementKind::Node && t.composite != (pass == 0)) continue;
                    const bool chosen = ImGui::MenuItem(t.typeName.c_str());
                    if (ImGui::IsItemHovered() && !t.description.empty()) ImGui::SetTooltip("%s", t.description.c_str());
                    if (!chosen) continue;
                    const std::string type = t.typeName;
                    if (kind == BTElementKind::Decorator)
                        Defer([nodeIndex, type] { if (g.doc.AddDecorator(nodeIndex, type, &g.editError)) g.editError.clear(); });
                    else if (kind == BTElementKind::Service)
                        Defer([nodeIndex, type] { if (g.doc.AddService(nodeIndex, type, &g.editError)) g.editError.clear(); });
                    else {
                        const ImVec2 pos = (nodeIndex >= 0) ? NewChildPos(nodeIndex) : ImVec2(0.0f, 0.0f);
                        Defer([nodeIndex, type, pos] {
                            if (BTNode* added = g.doc.AddNode(nodeIndex, type, pos.x, pos.y, &g.editError)) {
                                g.editError.clear();
                                g.selected = -1;
                                g.selectedNode = added;     // 次に並べ直すときに、足したノードを選ぶ
                            }
                            });
                    }
                }
            }
        }

        void RequestDeleteNode(int nodeIndex)
        {
            Defer([nodeIndex] {
                if (g.doc.DeleteNode(nodeIndex, &g.editError)) { g.editError.clear(); Select(-1, nullptr); }
                });
        }

    } // namespace bteditor

    void DrawBehaviorTreePanel(World& world, bool playing)
    {
        ImGui::SetNextWindowSize(ImVec2(1280.0f, 720.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Behavior Tree")) { ImGui::End(); return; }
        if (!g.loaded) OpenFile(BehaviorTreePathFromName(kAllyBehaviorTreeName));

        // 前のフレームに頼まれた、木の形を変える操作（AI-7b-2）。並べ直す前に行う
        if (g.pending && !g.dragging && !g.doc.IsChanging()) {
            std::function<void()> action = std::move(g.pending);
            g.pending = nullptr;
            g.message.clear();
            action();
        }
        // 数値をドラッグで直している途中に、欄が消えた（選択を変えた など）：その変更を確定する
        if (g.doc.IsChanging() && !g.dragging && !ImGui::IsAnyItemActive()) g.doc.EndChange();

        // Play を始めた・止めた：見る AI を選び直す（Play 用の World は Play のたびに作り直される）
        if (playing != g.wasPlaying) {
            g.wasPlaying = playing;
            g.debugAlly = EntityId{};
            g.showFile = false;
        }

        // ---- 上の行：ファイルと、直す道具 ----
        const std::string& path = g.doc.Path();
        const bool busy = g.dragging || g.doc.IsChanging();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(u8"ファイル");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::BeginCombo("##bt_file", path.empty() ? u8"（開いていない）" : path.c_str())) {
            if (ImGui::IsWindowAppearing()) ScanFiles();        // 開いたときだけ探す（毎フレームはフォルダを見ない）
            for (const std::string& f : g.files)
                if (ImGui::Selectable(f.c_str(), f == path) && f != path) RequestOpen(f);
            if (g.files.empty()) ImGui::TextDisabled(u8"Data/AI に .bt.json がありません");
            ImGui::EndCombo();
        }
        if (g.doc.IsDirty()) {          // 保存していない変更がある印（UE のアセットの「*」）
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "*");
        }
        ImGui::SameLine();
        if (ToolButton(u8"保存", g.doc.IsOpen() && g.doc.IsDirty() && g.doc.IsValid() && !busy)) {
            std::string err;
            if (g.doc.Save(&err)) { g.message = u8"保存しました（この木を使う AI は、次の Play から使います）"; g.editError.clear(); }
            else g.editError = err;
        }
        // 別名で保存（AI-7c）：今の木を Data/AI/<名前>.bt.json に写し、以後はそちらを直す（ロールごとの木を作るときに使う）
        static char saveAsName[64] = "";
        static std::string saveAsError;
        ImGui::SameLine();
        if (ToolButton(u8"別名で保存", g.doc.IsOpen() && g.doc.IsValid() && !busy)) {
            std::snprintf(saveAsName, sizeof(saveAsName), "%s_Copy", TreeNameFromPath(path).c_str());
            saveAsError.clear();
            ImGui::OpenPopup("bt_save_as");
        }
        if (ImGui::BeginPopup("bt_save_as")) {
            ImGui::TextUnformatted(u8"新しい木の名前（Data/AI/<名前>.bt.json に保存）");
            ImGui::SetNextItemWidth(260.0f);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool enter = ImGui::InputText("##bt_save_as_name", saveAsName, sizeof(saveAsName), ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::Button(u8"保存") || enter) {
                if (SaveAsName(saveAsName, saveAsError)) { g.editError.clear(); ImGui::CloseCurrentPopup(); }
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"やめる")) ImGui::CloseCurrentPopup();
            if (!saveAsError.empty()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kErrorCol), "%s", saveAsError.c_str());
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        if (ToolButton(u8"元に戻す", g.doc.CanUndo() && !busy)) { g.doc.Undo(); Select(-1, nullptr); g.message.clear(); g.editError.clear(); }
        ImGui::SameLine();
        if (ToolButton(u8"やり直す", g.doc.CanRedo() && !busy)) { g.doc.Redo(); Select(-1, nullptr); g.message.clear(); g.editError.clear(); }
        ImGui::SameLine();
        if (ToolButton(u8"自動で並べる", g.doc.IsOpen() && g.doc.Tree()->Root() && !busy)) {
            BehaviorTree& tree = *g.doc.Tree();
            g.editError.clear();
            g.message.clear();
            g.doc.BeginChange();
            Layout auto_;
            LayoutTree(tree, auto_, false);
            for (int i = 0; i < tree.NodeCount(); ++i) tree.EditNodeAt(i).SetEditorPos(auto_.boxes[i].pos.x, auto_.boxes[i].pos.y);
            g.doc.EndChange(&g.editError);
            g.fitRequested = true;
        }
        ImGui::SameLine();
        if (ToolButton(u8"読み直す", !path.empty() && !busy)) RequestOpen(path);
        ImGui::SameLine();
        if (ImGui::Button(u8"全体を表示（F）")) g.fitRequested = true;

        // 保存していない変更があるときの確かめ（ほかのファイルを開く・読み直す前）
        if (g.openConfirm) { ImGui::OpenPopup("bt_unsaved"); g.openConfirm = false; }
        if (ImGui::BeginPopupModal("bt_unsaved", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text(u8"「%s」に保存していない変更があります。", path.c_str());
            if (!g.doc.IsValid()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kErrorCol), u8"今の形は作りかけなので、保存できません。");
            if (ToolButton(u8"保存して開く", g.doc.IsValid())) {
                std::string err;
                if (g.doc.Save(&err)) OpenFile(g.pendingOpen); else g.editError = err;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"保存しないで開く")) { OpenFile(g.pendingOpen); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button(u8"やめる")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        // ---- Play 中：どの AI 仲間を見るか ----
        const BTInstance* inst = nullptr;
        const Blackboard* liveBB = nullptr;
        BehaviorTree* fileTree = g.doc.Tree();
        const BehaviorTree* shown = fileTree;
        if (playing) {
            g.allies.clear();
            for (const auto& slot : world.Slots())
                if (slot && slot->GetComponent<AllyComponent>()) g.allies.emplace_back(slot->id, slot->name);
            if (!g.showFile && !world.Get(g.debugAlly) && !g.allies.empty()) g.debugAlly = g.allies.front().first;   // 初めは1人目

            ImGui::AlignTextToFramePadding();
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
            ImGui::SameLine();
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
        const bool editable = !inst && shown && shown == fileTree;     // 直せるのはファイルの木を出しているときだけ（動いている木は見るだけ）
        if (inst) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kActiveCol), u8"動いている木：%s（%s）　黄色＝今動いているノード（見るだけ。直すのは「ファイルの木」で）",
                shown->Name().c_str(), shown->SourcePath().empty() ? u8"C++ の既定の木" : shown->SourcePath().c_str());
            if (!inst->IsRunning()) {       // 戦闘不能の間、木は止まっている（AllyComponent が Stop する）
                ImGui::SameLine();
                ImGui::TextDisabled(u8"　木は止まっています（戦闘不能）");
            }
        }
        else if (!g.loadError.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kErrorCol);
            ImGui::TextWrapped(u8"読めません：%s", g.loadError.c_str());
            ImGui::PopStyleColor();
        }
        else if (!g.editError.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kErrorCol);
            ImGui::TextWrapped(u8"できません：%s", g.editError.c_str());
            ImGui::PopStyleColor();
        }
        else if (g.doc.IsOpen() && !g.doc.IsValid()) {      // 作りかけ（AI-7b-2）：ゲームが読めないので保存しない
            ImGui::PushStyleColor(ImGuiCol_Text, kErrorCol);
            ImGui::TextWrapped(u8"作りかけ（保存できません）：%s", g.doc.Problem().c_str());
            ImGui::PopStyleColor();
        }
        else if (!g.message.empty()) {
            ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.6f, 1.0f), "%s", g.message.c_str());
        }
        else if (playing && g.allies.empty()) {
            ImGui::TextDisabled(u8"AI 仲間がいません（ファイルの木を出しています）");
        }
        else {
            ImGui::TextDisabled(u8"箱をドラッグで動かす（兄弟は左にあるほど先に動く）・右クリックで足す／消す・右ドラッグで画面を動かす・ホイールで拡大縮小");
        }

        // 描く木が変わった・直された：並べ直す（変わった木なら全体を表示し、選択を外す）
        Layout& L = inst ? g.runLayout : g.fileLayout;
        if (shown != g.shownTree) { g.shownTree = shown; Select(-1, nullptr); g.fitRequested = true; L.tree = nullptr; }
        if (shown && !inst && g.fileLayoutRev != g.doc.Revision()) {
            g.fileLayoutRev = g.doc.Revision();
            L.tree = nullptr;
            // 並べ替えで番号が変わっても、選んだノードを選んだままにする（ノードの場所は変わらないので、ポインタで探し直す）
            int idx = -1;
            for (int i = 0; i < shown->NodeCount() && g.selectedNode; ++i) if (&shown->NodeAt(i) == g.selectedNode) idx = i;
            Select(idx, shown);
        }
        if (shown && (L.tree != shown || static_cast<int>(L.boxes.size()) != shown->NodeCount())) LayoutTree(*shown, L);

        // ---- 左：キャンバス ----
        const float availW = ImGui::GetContentRegionAvail().x;
        const float canvasW = (std::max)(120.0f, availW - kDetailsW - ImGui::GetStyle().ItemSpacing.x);
        if (g.fitRequested && shown && shown->Root()) { g.canvas.FitToBounds(L.min, L.max); g.fitRequested = false; }
        g.canvas.Begin("bt_canvas", ImVec2(canvasW, 0.0f));
        if (shown) {
            const ImVec2 m = g.canvas.MouseGraph();
            auto hitBox = [&]() {
                auto inside = [&](int i) {
                    const NodeBox& b = L.boxes[i];
                    return m.x >= b.pos.x && m.x <= b.pos.x + b.size.x && m.y >= b.pos.y && m.y <= b.pos.y + b.size.y;
                    };
                // 上に描いた箱から：選んでいる箱（いちばん上）→ 後の番号の箱
                int hit = (g.selected >= 0 && g.selected < shown->NodeCount() && inside(g.selected)) ? g.selected : -1;
                for (int i = shown->NodeCount() - 1; i >= 0 && hit < 0; --i) if (inside(i)) hit = i;
                return hit;
                };
            // 箱を選ぶ（何も無い所なら選択を外す）。直せる木なら、そのまま左ドラッグで箱を動かせる
            if (g.canvas.Clicked()) {
                const int hit = hitBox();
                Select(hit, shown);
                if (editable && hit >= 0) {
                    g.dragNode = &fileTree->EditNodeAt(hit);
                    g.dragOffset = ImVec2(m.x - L.boxes[hit].pos.x, m.y - L.boxes[hit].pos.y);
                    g.dragging = false;
                    g.canvas.leftDragPans = false;      // 箱の上で押したので、左ドラッグは画面ではなく箱を動かす
                }
            }
            // 右クリック（AI-7b-2）：箱の上ならその箱のメニュー（選びもする）、何も無い所なら全体のメニュー
            if (editable && g.canvas.RightClicked()) {
                g.menuNode = hitBox();
                if (g.menuNode >= 0) Select(g.menuNode, shown);
                ImGui::OpenPopup(g.menuNode >= 0 ? "bt_node_menu" : "bt_bg_menu");
            }
            // 箱を動かす（AI-7b）。動かし始めに1回だけ履歴に積み、離したときに兄弟を左右の順に並べ替える（UE と同じ）
            if (g.dragNode) {
                const int idx = g.dragNode->Index();
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    if (!g.dragging && !g.doc.IsChanging() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
                        g.doc.BeginChange();
                        g.dragging = true;
                        g.message.clear();
                        g.editError.clear();
                    }
                    if (g.dragging) {
                        const float x = std::round(m.x - g.dragOffset.x), y = std::round(m.y - g.dragOffset.y);
                        g.dragNode->SetEditorPos(x, y);
                        L.boxes[idx].pos = ImVec2(x, y);
                    }
                }
                else {
                    if (g.dragging) {
                        const int parent = L.boxes[idx].parent;
                        if (parent >= 0) fileTree->EditNodeAt(parent).SortChildrenByEditorX();
                        if (!g.doc.EndChange(&g.editError)) g.message.clear();
                    }
                    g.dragNode = nullptr;
                    g.dragging = false;
                    g.canvas.leftDragPans = true;
                }
            }
            // Delete キーで選んだノードを消す（このウィンドウにフォーカスがあり、文字を入力していないとき）
            if (editable && g.selected >= 0 && !g.dragging && !ImGui::GetIO().WantTextInput
                && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(0x2E, false))
                RequestDeleteNode(g.selected);

            if (shown->Root()) DrawTree(*shown, L, inst);
            else if (editable) g.canvas.AddText(g.canvas.ToGraph(ImVec2(ImGui::GetWindowPos().x + 20.0f, ImGui::GetWindowPos().y + 20.0f)),
                kDimCol, u8"木が空です。右クリック →「根を作る」");
            if (editable) DrawCanvasMenus(*shown);
            if (g.canvas.Hovered() && ImGui::IsKeyPressed('F', false)) g.fitRequested = true;
        }
        g.canvas.End();

        // ---- 右：選んだノードの設定（AI-7b-2 から直せる）----
        ImGui::SameLine();
        ImGui::BeginChild("bt_details", ImVec2(0.0f, 0.0f), true);
        DrawDetails(world, shown, L, inst, liveBB, editable);
        ImGui::EndChild();

        ImGui::End();
    }

    // 木のファイルを選ぶ欄（AI-7c。Inspector の AllyComponent）。[一覧] [開く] ラベル の順に並べる
    bool BehaviorTreeFileField(const char* label, std::string& value, bool allowEmpty)
    {
        bool changed = false;
        ImGui::PushID(label);
        const ImGuiStyle& st = ImGui::GetStyle();
        const float openW = ImGui::CalcTextSize(u8"開く").x + st.FramePadding.x * 2.0f;
        ImGui::SetNextItemWidth((std::max)(80.0f, ImGui::CalcItemWidth() - openW - st.ItemInnerSpacing.x));
        if (ImGui::BeginCombo("##tree", value.empty() ? u8"（既定の木）" : value.c_str())) {
            if (ImGui::IsWindowAppearing()) ScanFiles();        // 開いたときだけフォルダを見る
            if (allowEmpty && ImGui::Selectable(u8"（既定の木）", value.empty()) && !value.empty()) { value.clear(); changed = true; }
            for (const std::string& f : g.files) {
                const std::string name = TreeNameFromPath(f);
                if (ImGui::Selectable(name.c_str(), name == value || f == value) && name != value) { value = name; changed = true; }
            }
            if (g.files.empty()) ImGui::TextDisabled(u8"Data/AI に .bt.json がありません");
            ImGui::EndCombo();
        }
        ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);
        if (ToolButton(u8"開く", !value.empty())) {         // 「Behavior Tree」ウィンドウに開く（保存していない変更があれば確かめる）
            RequestOpen(BehaviorTreePathFromName(value));
            ImGui::SetWindowFocus("Behavior Tree");
        }
        ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);
        ImGui::TextUnformatted(label);
        ImGui::PopID();
        return changed;
    }

} // namespace uel
