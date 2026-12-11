#include "Engine/Editor/AIDebugOverlay.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Components/AIPerceptionComponent.h"
#include "Engine/AI/Blackboard.h"
#include "Engine/AI/BehaviorTree.h"
#include "Engine/AI/UtilityAI.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace DirectX;

namespace uel {
    namespace {

        bool g_show = false;    // F3 で切り替え（アプリを閉じるまで覚えている）

        // キーの色（キーの番号の順に使う）。AllyComponent のキーの並びでは、追う相手 青・狙う敵 橙・回復 緑・起こす 赤
        const ImU32 kKeyCols[] = {
            IM_COL32(110, 190, 255, 255),
            IM_COL32(255, 150, 90, 255),
            IM_COL32(120, 230, 140, 255),
            IM_COL32(255, 90, 80, 255),
            IM_COL32(255, 220, 120, 255),
            IM_COL32(200, 150, 255, 255),
        };
        constexpr int kKeyColCount = sizeof(kKeyCols) / sizeof(kKeyCols[0]);
        const ImU32 kTextCol = IM_COL32(255, 255, 255, 240);
        const ImU32 kDimCol = IM_COL32(170, 170, 170, 220);        // 値が無い（「-」・false）
        const ImU32 kHeadCol = IM_COL32(255, 220, 120, 255);       // 見出し（「AI DEBUG」「BT」）
        const ImU32 kPanelCol = IM_COL32(0, 0, 0, 150);            // 文字の後ろの板
        const ImU32 kEdgeCol = IM_COL32(0, 0, 0, 150);             // 線の黒い縁

        // BT のノードの結果の色（AI-2）：動いている 黄・成功 緑・失敗 赤・止められた 橙・まだ動いていない 灰色
        ImU32 ResultColor(BTNodeResult r)
        {
            switch (r) {
            case BTNodeResult::Running: return IM_COL32(255, 220, 120, 255);
            case BTNodeResult::Success: return IM_COL32(120, 230, 140, 255);
            case BTNodeResult::Failure: return IM_COL32(255, 110, 100, 255);
            case BTNodeResult::Aborted: return IM_COL32(230, 150, 90, 255);
            case BTNodeResult::None:    break;
            }
            return kDimCol;
        }

        // 表の1行（左の文字と右の文字）。毎フレーム作り直すが、入れ物は使い回す（メモリを取り直さない）
        struct Row {
            float indent;           // 左の文字の字下げ（px）
            ImU32 leftCol, rightCol;
            char  left[96];
            char  right[96];
        };
        std::vector<Row>& Rows()
        {
            static std::vector<Row> rows;
            return rows;
        }
        Row& AddRow(float indent, ImU32 leftCol, ImU32 rightCol)
        {
            Rows().push_back(Row{ indent, leftCol, rightCol, {}, {} });
            return Rows().back();
        }

        // 3D の点を画面へ。カメラの後ろなら false（GuideOverlay.cpp と同じ式）
        bool Project(const OverlayView& v, FXMMATRIX vp, const XMFLOAT3& p, ImVec2& out)
        {
            const XMVECTOR c = XMVector4Transform(XMVectorSet(p.x, p.y, p.z, 1.0f), vp);
            const float w = XMVectorGetW(c);
            if (w <= 0.0001f) return false;
            out.x = v.imgPos.x + (XMVectorGetX(c) / w * 0.5f + 0.5f) * v.width;
            out.y = v.imgPos.y + (1.0f - (XMVectorGetY(c) / w * 0.5f + 0.5f)) * v.height;
            return true;
        }

        // 3D の線を画面へ。片方の端がカメラの後ろなら、カメラのすぐ前の面で切ってから写す（GuideOverlay.cpp と同じ）
        bool ProjectSegment(const OverlayView& v, FXMMATRIX vp, const XMFLOAT3& a, const XMFLOAT3& b, ImVec2& sa, ImVec2& sb)
        {
            const float kNearW = 0.1f;
            XMVECTOR ca = XMVector4Transform(XMVectorSet(a.x, a.y, a.z, 1.0f), vp);
            XMVECTOR cb = XMVector4Transform(XMVectorSet(b.x, b.y, b.z, 1.0f), vp);
            const float wa = XMVectorGetW(ca), wb = XMVectorGetW(cb);
            if (wa < kNearW && wb < kNearW) return false;
            if (wa < kNearW) ca = XMVectorLerp(ca, cb, (kNearW - wa) / (wb - wa));
            else if (wb < kNearW) cb = XMVectorLerp(cb, ca, (kNearW - wb) / (wa - wb));
            auto toScreen = [&](FXMVECTOR c) {
                const float w = XMVectorGetW(c);
                return ImVec2(v.imgPos.x + (XMVectorGetX(c) / w * 0.5f + 0.5f) * v.width,
                    v.imgPos.y + (1.0f - (XMVectorGetY(c) / w * 0.5f + 0.5f)) * v.height);
                };
            sa = toScreen(ca);
            sb = toScreen(cb);
            return true;
        }

        void ShadowText(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* txt)
        {
            dl->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 200), txt);
            dl->AddText(pos, col, txt);
        }

        // 胴体のあたり（線の端）
        XMFLOAT3 Chest(const TransformComponent& t)
        {
            return { t.position.x, t.position.y + 1.0f * t.scale.y, t.position.z };
        }

        // キー i の値を文字にする。色も返す（Entity のキーはキーの色、値が無いときは薄い灰色）
        void FormatValue(World& world, const Entity& self, const TransformComponent& selfT, const Blackboard& bb, int i,
            char* buf, size_t size, ImU32& outCol)
        {
            const BlackboardKey key = bb.KeyAt(i);
            outCol = kTextCol;
            switch (bb.KeyType(i)) {
            case BlackboardKeyType::Bool: {
                const bool b = bb.GetBool(key);
                snprintf(buf, size, "%s", b ? "true" : "false");
                if (!b) outCol = kDimCol;
                break;
            }
            case BlackboardKeyType::Int:
                snprintf(buf, size, "%d", bb.GetInt(key));
                break;
            case BlackboardKeyType::Float:
                snprintf(buf, size, "%.2f", bb.GetFloat(key));
                break;
            case BlackboardKeyType::Vector: {
                const XMFLOAT3 p = bb.GetVector(key);
                snprintf(buf, size, "(%.1f, %.1f, %.1f)", p.x, p.y, p.z);
                break;
            }
            case BlackboardKeyType::Entity: {
                const EntityId id = bb.GetEntity(key);
                Entity* e = id.IsValid() ? world.Get(id) : nullptr;
                if (!id.IsValid()) { snprintf(buf, size, "-"); outCol = kDimCol; break; }
                if (!e) { snprintf(buf, size, "(gone)"); outCol = kDimCol; break; }     // 覚えている相手が消えた（generation が合わない）
                outCol = kKeyCols[i % kKeyColCount];
                if (e == &self) { snprintf(buf, size, "self"); break; }
                const TransformComponent* et = e->GetComponent<TransformComponent>();
                if (!et) { snprintf(buf, size, "%s", e->name.c_str()); break; }
                const float dx = et->position.x - selfT.position.x, dz = et->position.z - selfT.position.z;
                snprintf(buf, size, "%s  %.1fm", e->name.c_str(), std::sqrt(dx * dx + dz * dz));
                break;
            }
            }
        }

        // BT の行（AI-2）：ノードを前順に、深さで字下げして並べる（木の形になる）。右に最後の結果。
        // 動いているノードは「> 」を付けて黄色。ノードの下に、付いている Decorator（[D] 名前 と止め方）と
        // Service（[S] 名前 と、次に動くまでの秒数）
        void AddBehaviorRows(const BTInstance& bt)
        {
            const BehaviorTree* tree = bt.Tree();
            if (!tree) return;
            const float step = 14.0f;       // 1段の字下げ
            Row& head = AddRow(0.0f, kHeadCol, kDimCol);
            snprintf(head.left, sizeof(head.left), "BT  %s", tree->Name().c_str());
            for (int n = 0; n < tree->NodeCount(); ++n) {
                const BTNode& node = tree->NodeAt(n);
                const bool active = bt.IsNodeActive(n);
                const BTNodeResult last = bt.LastResult(n);
                const float indent = step * node.Depth();
                Row& r = AddRow(indent, active ? ResultColor(BTNodeResult::Running) : kTextCol, ResultColor(last));
                snprintf(r.left, sizeof(r.left), "%s%s  (%s)", active ? "> " : "  ", node.Name().c_str(), node.TypeName());
                snprintf(r.right, sizeof(r.right), "%s", BTNodeResultName(last));
                UtilityChildView uv;            // UtilitySelector の子なら、結果の前に点数（AI-9b）
                if (UtilityChildScore(*tree, &bt, n, uv)) snprintf(r.right, sizeof(r.right), "%.2f%s  %s", uv.score, uv.picked ? "*" : " ", BTNodeResultName(last));
                for (int d = 0; d < node.DecoratorCount(); ++d) {
                    const BTDecorator& dec = node.DecoratorAt(d);
                    Row& dr = AddRow(indent + step, kDimCol, kDimCol);
                    snprintf(dr.left, sizeof(dr.left), "  [D] %s%s", dec.IsInversed() ? "NOT " : "", dec.Name().c_str());
                    if (dec.AbortMode() != BTAbortMode::None) snprintf(dr.right, sizeof(dr.right), "abort: %s", BTAbortModeName(dec.AbortMode()));
                    float x = 0.0f;             // UtilityScore なら「0 から 1 にした入力 → 点数」（AI-9b）
                    const auto* u = dynamic_cast<const BTDecorator_UtilityScore*>(&dec);
                    if (u && UtilityFactorInput(*tree, bt, n, d, x)) snprintf(dr.right, sizeof(dr.right), "%.2f -> %.2f", x, u->Curve().Evaluate(x));
                }
                for (int s = 0; s < node.ServiceCount(); ++s) {
                    const BTService& svc = node.ServiceAt(s);
                    Row& sr = AddRow(indent + step, kDimCol, active ? kTextCol : kDimCol);
                    snprintf(sr.left, sizeof(sr.left), "  [S] %s", svc.Name().c_str());
                    if (active) snprintf(sr.right, sizeof(sr.right), "%.2fs / %.2fs", bt.ServiceTimeLeft(svc.Index()), svc.Interval());
                    else        snprintf(sr.right, sizeof(sr.right), "every %.2fs", svc.Interval());
                }
            }
        }
        // ---- Perception（AI-8a）----
        const ImU32 kSightCol = IM_COL32(120, 200, 255, 160);     // 視野の扇
        const ImU32 kSeenCol = IM_COL32(120, 230, 140, 255);      // 今見えている相手
        const ImU32 kMemoryCol = IM_COL32(255, 210, 80, 255);     // 見えなくなったが覚えている相手
        const ImU32 kHeardCol = IM_COL32(200, 150, 255, 255);     // 音で知った相手・聞こえた音の輪（AI-8b）
        const ImU32 kHitCol = IM_COL32(255, 110, 100, 255);       // 攻撃されて知った相手（AI-8b）

        // 3D の線を1本（黒い縁＋色）
        void Line3D(ImDrawList* dl, const OverlayView& v, FXMMATRIX vp, const XMFLOAT3& a, const XMFLOAT3& b, ImU32 col, float width)
        {
            ImVec2 sa, sb;
            if (!ProjectSegment(v, vp, a, b, sa, sb)) return;
            dl->AddLine(sa, sb, kEdgeCol, width + 2.5f);
            dl->AddLine(sa, sb, col, width);
        }

        // 足元に視野の扇（見える距離・視野の角度）と、向きに関係なく気づく距離の輪。
        // 知っている相手へ線：見えている＝緑（胸へ）、覚えているだけ＝黄（最後に知った位置へ。そこに × の印）
        void DrawPerception(ImDrawList* dl, const OverlayView& v, FXMMATRIX vp, World& world, const AIPerceptionComponent& pc, const TransformComponent& t)
        {
            const float y = t.position.y + 0.05f;       // 地面すれすれ（地面に埋まらないよう少し上）
            const float yaw = pc.LastYaw() * 0.01745329f;
            const float half = pc.peripheralAngle * 0.5f * 0.01745329f;
            auto onGround = [&](float angle, float r) { return XMFLOAT3{ t.position.x + std::sin(angle) * r, y, t.position.z + std::cos(angle) * r }; };
            const XMFLOAT3 c{ t.position.x, y, t.position.z };

            // 扇：両端の線と弧（弧は 24 本の線に分ける）
            constexpr int kArcSegments = 24;
            Line3D(dl, v, vp, c, onGround(yaw - half, pc.sightRadius), kSightCol, 1.5f);
            Line3D(dl, v, vp, c, onGround(yaw + half, pc.sightRadius), kSightCol, 1.5f);
            for (int i = 0; i < kArcSegments; ++i) {
                const float a0 = yaw - half + 2.0f * half * i / kArcSegments;
                const float a1 = yaw - half + 2.0f * half * (i + 1) / kArcSegments;
                Line3D(dl, v, vp, onGround(a0, pc.sightRadius), onGround(a1, pc.sightRadius), kSightCol, 1.5f);
            }
            // 近くの輪
            for (int i = 0; i < kArcSegments; ++i) {
                const float a0 = 6.2831853f * i / kArcSegments, a1 = 6.2831853f * (i + 1) / kArcSegments;
                Line3D(dl, v, vp, onGround(a0, pc.nearRadius), onGround(a1, pc.nearRadius), kSightCol, 1.0f);
            }

            // 聞こえた音（AI-8b）：音の出た所に、1 秒かけて広がりながら薄くなる紫の輪
            for (const AIPerceptionComponent::HeardNoise& n : pc.RecentNoises()) {
                const float r = 0.5f + n.age * 2.5f;
                const int alpha = static_cast<int>(255.0f * (std::max)(0.0f, 1.0f - n.age));
                const ImU32 col = (kHeardCol & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
                auto around = [&](float angle) { return XMFLOAT3{ n.location.x + std::sin(angle) * r, n.location.y, n.location.z + std::cos(angle) * r }; };
                for (int i = 0; i < kArcSegments; ++i)
                    Line3D(dl, v, vp, around(6.2831853f * i / kArcSegments), around(6.2831853f * (i + 1) / kArcSegments), col, 1.5f);
            }

            // 知っている相手
            const XMFLOAT3 eye = pc.LastEye();
            for (const PerceivedActor& p : pc.Known()) {
                const Entity* e = world.Get(p.id);
                const TransformComponent* et = e ? e->GetComponent<TransformComponent>() : nullptr;
                if (p.visible && et) {
                    Line3D(dl, v, vp, eye, Chest(*et), kSeenCol, 2.0f);
                    continue;
                }
                // 色は知った感覚で変える（AI-8b）：見失った＝黄、音＝紫、攻撃された＝赤
                const ImU32 col = (p.sense == AISense::Hearing) ? kHeardCol : (p.sense == AISense::Damage) ? kHitCol : kMemoryCol;
                const XMFLOAT3 last{ p.lastKnownPos.x, p.lastKnownPos.y + 1.0f, p.lastKnownPos.z };
                Line3D(dl, v, vp, eye, last, col, 1.0f);
                ImVec2 s;
                if (Project(v, vp, last, s)) {          // 最後に知った位置に ×
                    const float r = 6.0f;
                    dl->AddLine(ImVec2(s.x - r, s.y - r), ImVec2(s.x + r, s.y + r), col, 2.0f);
                    dl->AddLine(ImVec2(s.x - r, s.y + r), ImVec2(s.x + r, s.y - r), col, 2.0f);
                }
            }
        }

        // 表の行：見出し（設定）と、知っている相手1人1行（見えている＝SEEN と距離、覚えているだけ＝MEMORY と見失ってからの秒数）
        void AddPerceptionRows(World& world, const AIPerceptionComponent& pc, const TransformComponent& t)
        {
            Row& head = AddRow(0.0f, kHeadCol, kDimCol);
            snprintf(head.left, sizeof(head.left), "Perception");
            snprintf(head.right, sizeof(head.right), "sight %.0fm  %.0fdeg  hear %.0fm", pc.sightRadius, pc.peripheralAngle, pc.hearingRange);
            if (pc.Known().empty()) {
                Row& r = AddRow(14.0f, kDimCol, kDimCol);
                snprintf(r.left, sizeof(r.left), "(none)");
                return;
            }
            for (const PerceivedActor& p : pc.Known()) {
                const Entity* e = world.Get(p.id);
                // 見えていない相手は、どの感覚で知ったかで書き分ける（AI-8b）：視覚で見失った＝MEMORY、音＝HEARD、攻撃された＝HIT BY
                const bool heard = !p.visible && p.sense == AISense::Hearing;
                const bool hit = !p.visible && p.sense == AISense::Damage;
                Row& r = AddRow(14.0f, kTextCol, p.visible ? kSeenCol : heard ? kHeardCol : hit ? kHitCol : kMemoryCol);
                snprintf(r.left, sizeof(r.left), "%s", e ? e->name.c_str() : "(gone)");
                const float dx = p.lastKnownPos.x - t.position.x, dz = p.lastKnownPos.z - t.position.z;
                if (p.visible) snprintf(r.right, sizeof(r.right), "SEEN  %.1fm", std::sqrt(dx * dx + dz * dz));
                else           snprintf(r.right, sizeof(r.right), "%s  %.1fs", heard ? "HEARD" : hit ? "HIT BY" : "MEMORY", p.age);
            }
        }
    } // namespace

    void DrawAIDebugOverlay(ImDrawList* dl, World& world, const OverlayView& v)
    {
        if (ImGui::IsKeyPressed(0x72, false)) g_show = !g_show;        // 0x72 = VK_F3
        if (!g_show) return;

        // 右上の見出し
        const char* title = "AI DEBUG (F3)";
        const ImVec2 tsz = ImGui::CalcTextSize(title);
        ShadowText(dl, ImVec2(v.imgPos.x + v.width - tsz.x - 20.0f, v.imgPos.y + 12.0f), kHeadCol, title);

        const XMMATRIX vp = XMMatrixMultiply(XMLoadFloat4x4(&v.view), XMLoadFloat4x4(&v.proj));
        const float lineH = ImGui::GetTextLineHeight();
        float panelY = v.imgPos.y + 12.0f + lineH + 10.0f;     // AI ごとの表を置く高さ（見出しの下から積む）

        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            const AllyComponent* al = slot->GetComponent<AllyComponent>();
            const TransformComponent* t = slot->GetComponent<TransformComponent>();
            if (!al || !t) continue;
            const Blackboard& bb = al->GetBlackboard();
            const int n = bb.KeyCount();
            if (n == 0) continue;       // まだ1回も Update されていない

            // 1) Entity のキーの相手へ、キーの色の線（自分自身なら胸に輪）
            const XMFLOAT3 from = Chest(*t);
            for (int i = 0; i < n; ++i) {
                if (bb.KeyType(i) != BlackboardKeyType::Entity) continue;
                const EntityId id = bb.GetEntity(bb.KeyAt(i));
                Entity* e = id.IsValid() ? world.Get(id) : nullptr;
                if (!e) continue;
                const ImU32 col = kKeyCols[i % kKeyColCount];
                if (e == slot.get()) {
                    ImVec2 s;
                    if (Project(v, vp, from, s)) { dl->AddCircle(s, 14.0f, kEdgeCol, 24, 4.0f); dl->AddCircle(s, 14.0f, col, 24, 2.0f); }
                    continue;
                }
                const TransformComponent* et = e->GetComponent<TransformComponent>();
                if (!et) continue;
                ImVec2 sa, sb;
                if (ProjectSegment(v, vp, from, Chest(*et), sa, sb)) {
                    dl->AddLine(sa, sb, kEdgeCol, 4.0f);
                    dl->AddLine(sa, sb, col, 1.5f);
                }
            }

            // 1b) Perception（AI-8a）：視野の扇と、知っている相手への線
            const AIPerceptionComponent* perception = slot->GetComponent<AIPerceptionComponent>();
            if (perception) DrawPerception(dl, v, vp, world, *perception, *t);
            // 2) 画面の右上に、AI ごとの表を上から順に積む（頭の上に出すと、並んで立つ2人の表が重なって読めない。
            //    UE の Gameplay Debugger と同じく決まった場所に出す）。
            //    行：名前 → Blackboard のキーと値 → BT のノード（AI-2）
            Rows().clear();
            {
                Row& r = AddRow(0.0f, kTextCol, kTextCol);
                snprintf(r.left, sizeof(r.left), "%s", slot->name.c_str());
            }
            for (int i = 0; i < n; ++i) {
                Row& r = AddRow(0.0f, kDimCol, kTextCol);
                snprintf(r.left, sizeof(r.left), "%s", bb.KeyName(i).c_str());
                FormatValue(world, *slot, *t, bb, i, r.right, sizeof(r.right), r.rightCol);
            }
            if (perception) AddPerceptionRows(world, *perception, *t);     // AI-8a
            AddBehaviorRows(al->GetBehavior());

            // 列の幅：左（字下げ ＋ 文字）のいちばん長いもの ＋ すき間 ＋ 右のいちばん長いもの
            float leftW = 0.0f, rightW = 0.0f;
            for (const Row& r : Rows()) {
                leftW = (std::max)(leftW, r.indent + ImGui::CalcTextSize(r.left).x);
                if (r.right[0]) rightW = (std::max)(rightW, ImGui::CalcTextSize(r.right).x);
            }
            const float gap = 12.0f, pad = 6.0f;
            const float w = leftW + gap + rightW;
            const float h = lineH * static_cast<float>(Rows().size());
            const float x0 = v.imgPos.x + v.width - 20.0f - w;
            const float y0 = panelY;
            dl->AddRectFilled(ImVec2(x0 - pad, y0 - pad), ImVec2(x0 + w + pad, y0 + h + pad), kPanelCol, 4.0f);
            float y = y0;
            for (const Row& r : Rows()) {
                ShadowText(dl, ImVec2(x0 + r.indent, y), r.leftCol, r.left);
                if (r.right[0]) ShadowText(dl, ImVec2(x0 + leftW + gap, y), r.rightCol, r.right);
                y += lineH;
            }
            panelY += h + pad * 2.0f + 8.0f;     // 次の AI の表は、この下
        }
    }

} // namespace uel
