// Behavior Tree のエディタの右の欄（AI-7b-2。BehaviorTreeEditor.cpp から分けた）。
//   ・ノードを選んでいるとき：名前・設定値・Decorator（止め方・反対にする）・Service（間隔）を直す、Decorator・Service を足す／消す／並べ替える
//   ・何も選んでいないとき：木の情報と Blackboard のキー（足す・名前・型・消す）。Play 中に AI を見ているときは今の値
// 設定値の欄は、ノードの VisitProperties の一覧をそのまま並べる（UE の Details パネルが UPROPERTY を並べるのと同じ）。
// だからノードに設定値を足しても、ここは直さなくてよい。
#include "Engine/Editor/BehaviorTreeEditorInternal.h"
#include "Engine/Scene/World.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace uel {
    namespace bteditor {
        namespace {

            const char* const kAbortLabels[] = { "None", "Self", "LowerPriority", "Both" };    // BTAbortMode の順
            const char* const kKeyTypeLabels[] = { "Bool", "Int", "Float", "Vector", "Entity" };   // BlackboardKeyType の順

            // ---- 直す1回分（UE の FScopedTransaction）----
            // ドラッグで数値を変えるときは、変え始めに1回だけ履歴に積み、離したときに確定する（取り消しも1回で戻る）
            void BeginEdit() { if (!g.doc.IsChanging()) g.doc.BeginChange(); }
            void EndEditIfDone() { if (ImGui::IsItemDeactivatedAfterEdit() && g.doc.IsChanging()) g.doc.EndChange(); }
            // チェック・選ぶ欄のように、1回で終わる変更
            template <class F> void EditOnce(F&& apply)
            {
                BeginEdit();
                apply();
                g.doc.EndChange();
            }

            // 文字の欄：入力している間は自分の写しを使い、確定したとき（ほかを押した・Enter）だけ true と新しい文字。
            // 毎フレーム今の名前を入れ直すので、入力中の文字を写しに分けて持つ
            bool InputName(const char* label, const std::string& current, std::string& out)
            {
                static ImGuiID editing = 0;
                static char editBuf[128];
                const ImGuiID id = ImGui::GetID(label);
                char local[128];
                char* buf = (editing == id) ? editBuf : local;
                if (editing != id) std::snprintf(local, sizeof(local), "%s", current.c_str());
                ImGui::InputText(label, buf, sizeof(local));
                if (ImGui::IsItemActivated()) { std::memcpy(editBuf, buf, sizeof(editBuf)); editing = id; }
                const bool done = ImGui::IsItemDeactivatedAfterEdit();
                if (done) out = (editing == id) ? editBuf : buf;
                if (!ImGui::IsItemActive() && editing == id) editing = 0;
                return done && out != current;
            }

            void Label(const char* name)
            {
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", name);
                ImGui::SameLine(kLabelX);
                ImGui::SetNextItemWidth(-1.0f);
            }

            // キーの欄の表示（名前と型）
            void KeyText(const Blackboard& bb, BlackboardKey key, char* buf, size_t n)
            {
                if (key.IsValid() && key.index < bb.KeyCount())
                    std::snprintf(buf, n, "%s (%s)", bb.KeyName(key.index).c_str(), BlackboardKeyTypeName(bb.KeyType(key.index)));
                else
                    std::snprintf(buf, n, "%s", u8"（なし）");
            }

            // ---- 設定値を読むだけで出す（動いている木を見ているとき）----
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
                    char buf[160];
                    KeyText(bb, key, buf, sizeof(buf));
                    ImGui::TextUnformatted(buf);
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

            // ---- 設定値を直す（ファイルの木）----
            // 値は写しで ImGui に渡し、変わったときだけ履歴に積んでから本物に入れる（直す前の形を履歴に残すため）
            class EditVisitor : public BTPropertyVisitor {
            public:
                explicit EditVisitor(const Blackboard& bb) : bb(bb) {}
                void Float(const char* name, float& value) override
                {
                    Label(name);
                    float v = value;
                    if (ImGui::DragFloat(Id(name), &v, 0.01f, 0.0f, 0.0f, "%.3g")) { BeginEdit(); value = v; }
                    EndEditIfDone();
                }
                void Int(const char* name, int& value) override
                {
                    Label(name);
                    int v = value;
                    if (ImGui::DragInt(Id(name), &v)) { BeginEdit(); value = v; }
                    EndEditIfDone();
                }
                void Bool(const char* name, bool& value) override
                {
                    Label(name);
                    bool v = value;
                    if (ImGui::Checkbox(Id(name), &v)) EditOnce([&] { value = v; });
                }
                void Enum(const char* name, int& value, const char* const* names, int count) override
                {
                    Label(name);
                    if (ImGui::BeginCombo(Id(name), (value >= 0 && value < count) ? names[value] : "?")) {
                        for (int i = 0; i < count; ++i)
                            if (ImGui::Selectable(names[i], i == value) && i != value) EditOnce([&] { value = i; });
                        ImGui::EndCombo();
                    }
                }
                // 使える型のキーだけを出す（型違いのキーは選べない）
                void Key(const char* name, BlackboardKey& key, unsigned allowedTypes) override
                {
                    Label(name);
                    char buf[160];
                    KeyText(bb, key, buf, sizeof(buf));
                    const bool missing = !key.IsValid();
                    if (missing) ImGui::PushStyleColor(ImGuiCol_Text, kErrorCol);
                    const bool open = ImGui::BeginCombo(Id(name), buf);
                    if (missing) ImGui::PopStyleColor();
                    if (open) {
                        int shown = 0;
                        for (int i = 0; i < bb.KeyCount(); ++i) {
                            if (allowedTypes != 0 && (allowedTypes & (1u << static_cast<unsigned>(bb.KeyType(i)))) == 0) continue;
                            ++shown;
                            KeyText(bb, BlackboardKey{ i }, buf, sizeof(buf));
                            if (ImGui::Selectable(buf, i == key.index) && i != key.index) EditOnce([&] { key = BlackboardKey{ i }; });
                        }
                        if (shown == 0) ImGui::TextDisabled(u8"使える型のキーがありません（下の Blackboard で足す）");
                        ImGui::EndCombo();
                    }
                }
                int count = 0;
            private:
                const char* Id(const char* name) { ++count; std::snprintf(id, sizeof(id), "##p_%s", name); return id; }
                const Blackboard& bb;
                char id[96] = {};
            };

            template <class T> void PropsSection(T& element, const Blackboard& bb, bool editable)
            {
                if (editable) {
                    EditVisitor v(bb);
                    element.VisitProperties(v);
                    if (v.count == 0) ImGui::TextDisabled(u8"（設定なし）");
                }
                else {
                    ShowVisitor v(bb);
                    element.VisitProperties(v);
                    if (v.count == 0) ImGui::TextDisabled(u8"（設定なし）");
                }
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

            // ---- Utility の点数とカーブ（AI-9b）----
            const ImVec4 kLiveScoreCol(0.47f, 0.78f, 1.0f, 1.0f);      // AI が出した点数（水色）
            const ImVec4 kPickedScoreCol(1.0f, 0.82f, 0.31f, 1.0f);    // そのフレームに使った子（黄色。動いているノードと同じ）

            // UtilitySelector の子の点数を1行で
            void ScoreLine(const UtilityChildView& v)
            {
                if (!v.live) { ImGui::TextDisabled(u8"点数：%.2f（Constant だけで計算）", v.score); return; }
                ImGui::TextColored(v.picked ? kPickedScoreCol : kLiveScoreCol, u8"点数：%.2f%s%s", v.score,
                    v.picked ? u8"（使った）" : "", v.fresh ? "" : u8"（木が止まる前の値）");
            }

            // UtilitySelector を選んでいるとき：子の点数を棒で並べる（実行の順＝左の子から）
            void DrawUtilityChildren(const BehaviorTree& tree, const BTInstance* inst, const BTNode& n)
            {
                const auto* us = dynamic_cast<const BTComposite_UtilitySelector*>(&n);
                if (!us) return;
                ImGui::Separator();
                ImGui::TextUnformatted(inst ? u8"子の点数（今）" : u8"子の点数");
                char buf[32];
                for (int c = 0; c < n.ChildCount(); ++c) {
                    const BTNode& child = n.ChildAt(c);
                    ImGui::TextDisabled("%s", NodeTitle(child));
                    ImGui::SameLine(kLabelX);
                    UtilityChildView v;
                    if (!UtilityChildScore(tree, inst, child.Index(), v)) { ImGui::TextDisabled(u8"Play 中に出ます"); continue; }
                    const ImVec4 col = !v.live ? ImVec4(0.55f, 0.55f, 0.6f, 1.0f) : (v.picked ? kPickedScoreCol : kLiveScoreCol);
                    std::snprintf(buf, sizeof(buf), "%.2f", v.score);
                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, col);
                    ImGui::ProgressBar(v.score, ImVec2(-ImGui::CalcTextSize("0.000").x, 0.0f), "");     // 数字は棒の右に（棒の上だと色によって読めない）
                    ImGui::PopStyleColor();
                    ImGui::SameLine();
                    ImGui::TextColored(col, "%s", buf);
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                ImGui::TextWrapped(u8"動いている子より %.2f 高い子が出たときだけ乗り換える（switchMargin）", us->SwitchMargin());
                ImGui::PopStyleColor();
            }

            // UtilityScore のカーブの絵：横＝0 から 1 に直した入力（下に元の範囲）、縦＝点数（0 から 1）。
            // x01 が 0 以上なら、その入力の点（Play 中に AI が最後に使った入力）
            void DrawCurveGraph(const BTDecorator_UtilityScore& u, float x01)
            {
                const float w = ImGui::GetContentRegionAvail().x;
                const float h = 110.0f;
                const float padL = 18.0f;                       // 左の「0」「1」の分
                const float padB = ImGui::GetFontSize() + 2.0f; // 下の範囲の文字の分
                const ImVec2 o = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(w, h + padB));              // 場所を取る（描くのは下の ImDrawList）
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 a(o.x + padL, o.y), e(o.x + w - 4.0f, o.y + h);   // グラフの枠
                auto toScreen = [&](float x, float y) { return ImVec2(a.x + (e.x - a.x) * x, e.y - (e.y - a.y) * y); };

                dl->AddRectFilled(a, e, IM_COL32(24, 26, 30, 255));
                for (int k = 1; k < 4; ++k) {                   // 0.25 ごとの目盛り
                    const float t = k * 0.25f;
                    dl->AddLine(toScreen(t, 0.0f), toScreen(t, 1.0f), IM_COL32(58, 60, 68, 255));
                    dl->AddLine(toScreen(0.0f, t), toScreen(1.0f, t), IM_COL32(58, 60, 68, 255));
                }
                dl->AddRect(a, e, IM_COL32(90, 92, 100, 255));

                // カーブ（64 本の線に分ける。Step の段差も見えるように細かめ。配列は関数の中に置くのでメモリは取らない）
                constexpr int kSegments = 64;
                ImVec2 pts[kSegments + 1];
                const UtilityCurve& c = u.Curve();
                for (int k = 0; k <= kSegments; ++k) {
                    const float x = static_cast<float>(k) / kSegments;
                    pts[k] = toScreen(x, c.Evaluate(x));
                }
                dl->AddPolyline(pts, kSegments + 1, ImGui::GetColorU32(kLiveScoreCol), false, 2.0f);

                // 文字：縦の 0 と 1、下に元の範囲（rangeMin が左、rangeMax が右）
                const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                dl->AddText(ImVec2(o.x + 2.0f, a.y), dim, "1");
                dl->AddText(ImVec2(o.x + 2.0f, e.y - ImGui::GetFontSize()), dim, "0");
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.3g", u.RangeMin());
                dl->AddText(ImVec2(a.x, e.y + 1.0f), dim, buf);
                std::snprintf(buf, sizeof(buf), "%.3g", u.RangeMax());
                dl->AddText(ImVec2(e.x - ImGui::CalcTextSize(buf).x, e.y + 1.0f), dim, buf);

                // 今の入力の点（Play 中）
                if (x01 >= 0.0f) {
                    const ImVec2 p = toScreen(x01, c.Evaluate(x01));
                    dl->AddLine(toScreen(x01, 0.0f), p, IM_COL32(255, 210, 80, 140));
                    dl->AddCircleFilled(p, 5.0f, kActiveCol);
                    dl->AddCircle(p, 5.0f, IM_COL32(0, 0, 0, 255));
                }
            }

            // Decorator の欄の下：UtilityScore ならカーブの絵と、今の入力 → 点数
            void DrawUtilityFactor(const BehaviorTree& tree, const BTInstance* inst, int nodeIndex, int decoratorIndex, const BTDecorator& dec)
            {
                const auto* u = dynamic_cast<const BTDecorator_UtilityScore*>(&dec);
                if (!u) return;
                float x = -1.0f;
                const bool live = inst && UtilityFactorInput(tree, *inst, nodeIndex, decoratorIndex, x);
                DrawCurveGraph(*u, live ? x : -1.0f);
                if (live) ImGui::TextColored(kPickedScoreCol, u8"今：入力 %.2f → 点数 %.2f", x, u->Curve().Evaluate(x));
                else {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                    ImGui::TextWrapped(u8"横＝入力（%.3g から %.3g を 0 から 1 にした値）、縦＝点数。Play 中に AI を見ると今の入力に点が出ます", u->RangeMin(), u->RangeMax());
                    ImGui::PopStyleColor();
                }
            }



            // 上へ・下へ・消す の小さいボタン（Decorator・Service の行）。押したものを返す：-1 上へ、+1 下へ、2 消す、0 なし
            int RowButtons(int i, int count)
            {
                int result = 0;
                ImGui::SameLine();
                if (ToolButton(u8"上へ", i > 0)) result = -1;
                ImGui::SameLine();
                if (ToolButton(u8"下へ", i + 1 < count)) result = +1;
                ImGui::SameLine();
                if (ImGui::SmallButton(u8"消す")) result = 2;
                return result;
            }

            // ---- 何も選んでいないとき：木の情報と Blackboard ----
            void DrawTreeInfo(World& world, const BehaviorTree& tree, const Blackboard* liveBB, bool editable)
            {
                const Blackboard& bb = tree.BlackboardTemplate();
                char buf[192];
                ImGui::Text(u8"木：%s", tree.Name().c_str());
                ImGui::TextDisabled("%s", tree.SourcePath().empty() ? u8"（C++ の既定の木）" : tree.SourcePath().c_str());
                ImGui::Text(u8"ノード %d 個・Service %d 個", tree.NodeCount(), tree.ServiceCount());
                ImGui::TextDisabled(editable ? u8"箱をクリックで設定、右クリックで足す・消す" : u8"箱をクリックすると、設定が出ます");
                ImGui::Separator();
                ImGui::TextUnformatted(liveBB ? u8"Blackboard（今の値）" : u8"Blackboard のキー");

                if (!editable) {
                    float labelW = 0.0f;        // 値の列は、いちばん長いキーの名前の右から
                    for (int i = 0; i < bb.KeyCount(); ++i) labelW = (std::max)(labelW, ImGui::CalcTextSize(bb.KeyName(i).c_str()).x);
                    for (int i = 0; i < bb.KeyCount(); ++i) {
                        ImGui::TextDisabled("%s", bb.KeyName(i).c_str());
                        ImGui::SameLine(labelW + 24.0f);
                        if (liveBB && i < liveBB->KeyCount()) { BlackboardValue(world, *liveBB, i, buf, sizeof(buf)); ImGui::TextUnformatted(buf); }
                        else ImGui::TextUnformatted(BlackboardKeyTypeName(bb.KeyType(i)));
                    }
                    return;
                }

                // 直せる：名前・型・消す（UE の Blackboard エディタ）。使っている設定は番号で持っているので、名前を変えても付いてくる
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                ImGui::TextWrapped(u8"名前は確定（Enter・ほかを押す）したときに変わります");
                ImGui::PopStyleColor();
                for (int i = 0; i < bb.KeyCount(); ++i) {
                    ImGui::PushID(i);
                    std::string name;
                    ImGui::SetNextItemWidth(150.0f);
                    if (InputName("##key_name", bb.KeyName(i), name))
                    {
                        if (g.doc.RenameKey(i, name, &g.editError)) g.editError.clear(); else g.message.clear();
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(90.0f);
                    const int type = static_cast<int>(bb.KeyType(i));
                    if (ImGui::BeginCombo("##key_type", kKeyTypeLabels[type])) {
                        for (int t = 0; t < 5; ++t)
                            if (ImGui::Selectable(kKeyTypeLabels[t], t == type) && t != type)
                            {
                                if (g.doc.SetKeyType(i, static_cast<BlackboardKeyType>(t), &g.editError)) g.editError.clear(); else g.message.clear();
                            }
                        ImGui::EndCombo();
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(u8"消す")) {
                        const int index = i;
                        Defer([index] { if (g.doc.RemoveKey(index, &g.editError)) g.editError.clear(); });
                    }
                    if (ImGui::IsItemHovered()) {
                        const std::vector<std::string> users = g.doc.KeyUsers(i);     // マウスを乗せている間だけ数える
                        if (!users.empty()) {
                            ImGui::BeginTooltip();
                            ImGui::TextUnformatted(u8"使っている所（消せません）");
                            for (const std::string& u : users) ImGui::BulletText("%s", u.c_str());
                            ImGui::EndTooltip();
                        }
                    }
                    ImGui::PopID();
                }
                if (ImGui::Button(u8"+ キーを足す")) {
                    Defer([] {
                        if (g.doc.AddKey(g.doc.UniqueKeyName("NewKey"), BlackboardKeyType::Entity, &g.editError)) g.editError.clear();
                        });
                }
            }

        } // namespace

        void DrawDetails(World& world, const BehaviorTree* tree, const Layout& L, const BTInstance* inst, const Blackboard* liveBB, bool editable)
        {
            if (!tree) { ImGui::TextDisabled(u8"木がありません"); return; }
            if (g.selected < 0 || g.selected >= tree->NodeCount() || g.selected >= static_cast<int>(L.boxes.size())) {
                DrawTreeInfo(world, *tree, liveBB, editable);
                return;
            }

            // 直せるのはファイルの木（editable のとき tree は g.doc.Tree() と同じ）
            BTNode& n = const_cast<BehaviorTree*>(tree)->EditNodeAt(g.selected);
            const Blackboard& bb = tree->BlackboardTemplate();
            const NodeBox& b = L.boxes[g.selected];
            const int nodeIndex = g.selected;

            if (editable) {
                std::string name;
                Label(u8"名前");
                if (InputName("##node_name", n.Name(), name)) EditOnce([&] { n.SetName(name); });
            }
            else {
                ImGui::Text("%s", NodeTitle(n));
            }
            ImGui::TextDisabled("%s", n.TypeName());
            if (const BTNodeTypeInfo* info = GetBTNodeRegistry().Find(n.TypeName()))
                if (!info->description.empty()) ImGui::TextWrapped("%s", info->description.c_str());
            if (b.parent >= 0) ImGui::Text(u8"親の中の順番：%d 番目", b.order + 1);
            if (inst) {
                const BTNodeResult res = inst->LastResult(g.selected);
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ResultCol(res)), u8"状態：%s%s", inst->IsNodeActive(g.selected) ? u8"動いている  " : "",
                    BTNodeResultName(res));
            }

            UtilityChildView uv;            // UtilitySelector の子なら点数（AI-9b）
            if (UtilityChildScore(*tree, inst, nodeIndex, uv)) ScoreLine(uv);

            ImGui::Separator();
            ImGui::TextUnformatted(u8"設定");
            ImGui::PushID("node_props");
            PropsSection(n, bb, editable);
            ImGui::PopID();
            DrawUtilityChildren(*tree, inst, n);     // UtilitySelector なら子の点数（AI-9b）
            // ---- Decorator（上から順に調べる。全部通れば入る）----
            for (int d = 0; d < n.DecoratorCount(); ++d) {
                BTDecorator& dec = n.EditDecoratorAt(d);
                ImGui::PushID(1000 + d);
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.55f, 0.75f, 1.0f, 1.0f), "[D] %s", dec.Name().empty() ? dec.TypeName() : dec.Name().c_str());
                if (editable) {
                    const int act = RowButtons(d, n.DecoratorCount());
                    if (act == -1 || act == 1) { const int from = d, to = d + act; Defer([nodeIndex, from, to] { g.doc.MoveDecorator(nodeIndex, from, to); }); }
                    if (act == 2) { const int at = d; Defer([nodeIndex, at] { g.doc.RemoveDecorator(nodeIndex, at); }); }
                }
                ImGui::TextDisabled("%s", dec.TypeName());
                if (editable) {
                    std::string name;
                    Label(u8"名前");
                    if (InputName("##dec_name", dec.Name(), name)) EditOnce([&] { dec.SetName(name); });
                    Label(u8"止め方");
                    const int mode = static_cast<int>(dec.AbortMode());
                    if (ImGui::BeginCombo("##abort", kAbortLabels[mode])) {
                        for (int m = 0; m < 4; ++m)
                            if (ImGui::Selectable(kAbortLabels[m], m == mode) && m != mode) EditOnce([&] { dec.SetAbortMode(static_cast<BTAbortMode>(m)); });
                        ImGui::EndCombo();
                    }
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip(u8"条件が変わったら止める枝\nSelf：自分の枝（条件が成り立たなくなったら）\nLowerPriority：後ろの子（条件が成り立ったら）\nBoth：両方");
                    Label(u8"反対にする");
                    bool inv = dec.IsInversed();
                    if (ImGui::Checkbox("##inverse", &inv)) EditOnce([&] { dec.SetInversed(inv); });
                }
                else {
                    ImGui::TextDisabled("abort");   ImGui::SameLine(kLabelX); ImGui::TextUnformatted(BTAbortModeName(dec.AbortMode()));
                    ImGui::TextDisabled("inverse"); ImGui::SameLine(kLabelX); ImGui::TextUnformatted(dec.IsInversed() ? "true" : "false");
                }
                PropsSection(dec, bb, editable);
                DrawUtilityFactor(*tree, inst, nodeIndex, d, dec);     // UtilityScore ならカーブの絵（AI-9b）
                ImGui::PopID();
            }

            // ---- Service（上から順に動く）----
            for (int s = 0; s < n.ServiceCount(); ++s) {
                BTService& svc = n.EditServiceAt(s);
                ImGui::PushID(2000 + s);
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.6f, 1.0f), "[S] %s", svc.Name().empty() ? svc.TypeName() : svc.Name().c_str());
                if (editable) {
                    const int act = RowButtons(s, n.ServiceCount());
                    if (act == -1 || act == 1) { const int from = s, to = s + act; Defer([nodeIndex, from, to] { g.doc.MoveService(nodeIndex, from, to); }); }
                    if (act == 2) { const int at = s; Defer([nodeIndex, at] { g.doc.RemoveService(nodeIndex, at); }); }
                }
                ImGui::TextDisabled("%s", svc.TypeName());
                if (editable) {
                    std::string name;
                    Label(u8"名前");
                    if (InputName("##svc_name", svc.Name(), name)) EditOnce([&] { svc.SetName(name); });
                    Label(u8"間隔（秒）");
                    float iv = svc.Interval();
                    if (ImGui::DragFloat("##interval", &iv, 0.01f, 0.0f, 10.0f, "%.2f")) { BeginEdit(); svc.SetInterval((std::max)(0.0f, iv)); }
                    EndEditIfDone();
                }
                else {
                    ImGui::TextDisabled("interval"); ImGui::SameLine(kLabelX); ImGui::Text(u8"%.2f 秒", svc.Interval());
                }
                if (inst && inst->IsNodeActive(g.selected)) {
                    ImGui::TextDisabled(u8"次まで"); ImGui::SameLine(kLabelX); ImGui::Text(u8"%.2f 秒", inst->ServiceTimeLeft(svc.Index()));
                }
                PropsSection(svc, bb, editable);
                ImGui::PopID();
            }

            // ---- 足す・消す（右クリックのメニューと同じ）----
            if (editable) {
                ImGui::Separator();
                if (ImGui::Button(u8"+ Decorator")) ImGui::OpenPopup("bt_add_dec");
                ImGui::SameLine();
                if (ImGui::Button(u8"+ Service")) ImGui::OpenPopup("bt_add_svc");
                if (dynamic_cast<const BTComposite*>(&n)) {
                    ImGui::SameLine();
                    if (ImGui::Button(u8"+ 子ノード")) ImGui::OpenPopup("bt_add_child");
                }
                if (ImGui::BeginPopup("bt_add_dec")) { AddElementMenuItems(nodeIndex, BTElementKind::Decorator); ImGui::EndPopup(); }
                if (ImGui::BeginPopup("bt_add_svc")) { AddElementMenuItems(nodeIndex, BTElementKind::Service); ImGui::EndPopup(); }
                if (ImGui::BeginPopup("bt_add_child")) { AddElementMenuItems(nodeIndex, BTElementKind::Node); ImGui::EndPopup(); }
                if (ImGui::Button(u8"このノードを消す（子も一緒に。Delete）")) RequestDeleteNode(nodeIndex);
            }
        }

    } // namespace bteditor
} // namespace uel
