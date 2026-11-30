#include "Engine/Editor/AIDebugOverlay.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/AI/Blackboard.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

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
        const ImU32 kPanelCol = IM_COL32(0, 0, 0, 150);            // 文字の後ろの板
        const ImU32 kEdgeCol = IM_COL32(0, 0, 0, 150);             // 線の黒い縁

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

    } // namespace

    void DrawAIDebugOverlay(ImDrawList* dl, World& world, const OverlayView& v)
    {
        if (ImGui::IsKeyPressed(0x72, false)) g_show = !g_show;        // 0x72 = VK_F3
        if (!g_show) return;

        // 右上の見出し
        const char* title = "AI DEBUG (F3)";
        const ImVec2 tsz = ImGui::CalcTextSize(title);
        ShadowText(dl, ImVec2(v.imgPos.x + v.width - tsz.x - 20.0f, v.imgPos.y + 12.0f), IM_COL32(255, 220, 120, 255), title);

        const XMMATRIX vp = XMMatrixMultiply(XMLoadFloat4x4(&v.view), XMLoadFloat4x4(&v.proj));
        const float lineH = ImGui::GetTextLineHeight();
        float panelY = v.imgPos.y + 12.0f + lineH + 10.0f;     // AI ごとの表を置く高さ（見出しの下から積む）
        char buf[160];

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

            // 2) 画面の右上に、AI ごとの表（1行目に名前、その下にキーと値）。上から順に積む。
            //    頭の上に出すと、並んで立つ2人の表が重なって読めないので、決まった場所に出す（UE の Gameplay Debugger と同じ）。
            //    列の幅：キーの名前のいちばん長いもの ＋ すき間、値のいちばん長いもの
            float nameW = 0.0f, valueW = 0.0f;
            for (int i = 0; i < n; ++i) {
                nameW = (std::max)(nameW, ImGui::CalcTextSize(bb.KeyName(i).c_str()).x);
                ImU32 col;
                FormatValue(world, *slot, *t, bb, i, buf, sizeof(buf), col);
                valueW = (std::max)(valueW, ImGui::CalcTextSize(buf).x);
            }
            const float gap = 12.0f, pad = 6.0f;
            const float w = (std::max)(nameW + gap + valueW, ImGui::CalcTextSize(slot->name.c_str()).x);
            const float h = lineH * (n + 1);
            const float x0 = v.imgPos.x + v.width - 20.0f - w;
            const float y0 = panelY;
            dl->AddRectFilled(ImVec2(x0 - pad, y0 - pad), ImVec2(x0 + w + pad, y0 + h + pad), kPanelCol, 4.0f);
            ShadowText(dl, ImVec2(x0, y0), kTextCol, slot->name.c_str());
            for (int i = 0; i < n; ++i) {
                const float y = y0 + lineH * (i + 1);
                ShadowText(dl, ImVec2(x0, y), kDimCol, bb.KeyName(i).c_str());
                ImU32 col;
                FormatValue(world, *slot, *t, bb, i, buf, sizeof(buf), col);
                ShadowText(dl, ImVec2(x0 + nameW + gap, y), col, buf);
            }
            panelY += h + pad * 2.0f + 8.0f;     // 次の AI の表は、この下
        }
    }

} // namespace uel
