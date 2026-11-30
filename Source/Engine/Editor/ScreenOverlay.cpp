#include "Engine/Editor/ScreenOverlay.h"
#include "Engine/Components/ScreenUIComponent.h"
#include "Engine/Game/GameFlow.h"
#include "Engine/Game/Role.h"
#include "Engine/Scene/World.h"
#include <imgui.h>
#include <cfloat>
#include <cstdio>
#include <string>

namespace uel {
    namespace {

        // 横の真ん中に文字を書く（大きさを指定できるように、ImGui のフォントで直接描く）。
        // 後ろの Scene の物と重なっても読めるように、黒い影を先に描く（HUD の shadowText と同じ考え方）
        void CenterText(ImDrawList* dl, ImFont* font, const OverlayView& v, const char* txt, float size, float y, ImU32 col)
        {
            const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, txt);
            const ImVec2 pos(v.imgPos.x + (v.width - ts.x) * 0.5f, y);
            dl->AddText(font, size, ImVec2(pos.x + 2.0f, pos.y + 2.0f), IM_COL32(0, 0, 0, 190), txt);
            dl->AddText(font, size, pos, col, txt);
        }

        // ロールの色（AI 仲間の名札と同じ。Tank 青・DPS 橙・Support 緑）
        ImU32 RoleColor(Role r)
        {
            switch (r) {
            case Role::Tank:    return IM_COL32(110, 170, 255, 255);
            case Role::DPS:     return IM_COL32(255, 150, 90, 255);
            case Role::Support: return IM_COL32(120, 230, 140, 255);
            }
            return IM_COL32(255, 255, 255, 255);
        }

        // Result の中身（5-5a）。y から下へ書き、次に書く高さを返す。
        // 値は GameRule が決着したときに GameFlow に書いたもの（ここでは World を探さない）
        float DrawResult(ImDrawList* dl, ImFont* font, const OverlayView& v, const GameFlow& flow, float y)
        {
            const bool clear = (flow.lastResult == "CLEAR");
            CenterText(dl, font, v, flow.lastResult.c_str(), 40.0f, y, clear ? IM_COL32(120, 230, 120, 255) : IM_COL32(255, 90, 90, 255));
            y += 50.0f;

            if (!clear) {       // ゲームオーバーの理由
                const char* why = nullptr;
                if (flow.lastLoseReason == LoseReason::PlayerDead)     why = u8"プレイヤーが倒れた";
                else if (flow.lastLoseReason == LoseReason::PartyDown) why = u8"3人とも戦えなくなった";
                if (why) { CenterText(dl, font, v, why, 22.0f, y, IM_COL32(255, 160, 150, 255)); y += 36.0f; }
            }

            char buf[96];
            const float rowSize = 24.0f, rowStep = 32.0f;
            const ImU32 white = IM_COL32(230, 230, 230, 255);

            snprintf(buf, sizeof(buf), u8"ロール  %s", RoleName(flow.lastRole));
            CenterText(dl, font, v, buf, rowSize, y, RoleColor(flow.lastRole)); y += rowStep;

            const int   minutes = (int)(flow.lastTime / 60.0f);
            const float seconds = flow.lastTime - minutes * 60.0f;
            snprintf(buf, sizeof(buf), u8"タイム  %d:%04.1f", minutes, seconds);
            CenterText(dl, font, v, buf, rowSize, y, white); y += rowStep;

            if (flow.lastStopCount > 0) {     // 案内ロボットのいる Stage だけ（WAVE の数え方は HUD と同じ＝着いた止まる場所の数）
                snprintf(buf, sizeof(buf), u8"到達  WAVE %d / %d%s", flow.lastStopsReached, flow.lastStopCount,
                    flow.lastBossDefeated ? u8"   ボス撃破" : "");
                CenterText(dl, font, v, buf, rowSize, y, flow.lastBossDefeated ? IM_COL32(255, 215, 90, 255) : white);
                y += rowStep;
            }
            return y + 4.0f;
        }

        // 影付きの文字を、決まった位置に書く（表の中身。CenterText と同じ影）
        void ShadowText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* txt)
        {
            dl->AddText(font, size, ImVec2(pos.x + 2.0f, pos.y + 2.0f), IM_COL32(0, 0, 0, 190), txt);
            dl->AddText(font, size, pos, col, txt);
        }

        // チームの成績の表（5-5b）。y から下へ書き、次に書く高さを返す。
        // 列：ロール ／ 倒した数 ／ ダメージ ／ 回復量。行は Role の順（Tank / DPS / Support）で、プレイヤーの行に YOU と明るい帯。
        // 数字は列の右にそろえる。値は GameFlow::stats（数えるのは ApplyShotDamage と回復の処理）
        float DrawTeamStats(ImDrawList* dl, ImFont* font, const OverlayView& v, const GameFlow& flow, float y)
        {
            const float size = 20.0f, rowH = 28.0f;
            const float colW[4] = { 170.0f, 100.0f, 110.0f, 110.0f };     // 名前の列だけ左そろえ、ほかは右そろえ
            const float tableW = colW[0] + colW[1] + colW[2] + colW[3];
            const float left = v.imgPos.x + (v.width - tableW) * 0.5f;
            const ImU32 gray = IM_COL32(190, 190, 190, 255), white = IM_COL32(235, 235, 235, 255);

            // 右そろえで書く（列の右端から文字の幅を引く）
            auto rightText = [&](float colRight, float rowY, ImU32 col, const char* txt) {
                const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, txt);
                ShadowText(dl, font, size, ImVec2(colRight - ts.x - 8.0f, rowY), col, txt);
                };
            const float c1 = left + colW[0], c2 = c1 + colW[1], c3 = c2 + colW[2], c4 = c3 + colW[3];   // 各列の右端

            // 見出しの行
            ShadowText(dl, font, size, ImVec2(left + 8.0f, y), gray, u8"成績");
            rightText(c2, y, gray, u8"倒した数");
            rightText(c3, y, gray, u8"ダメージ");
            rightText(c4, y, gray, u8"回復量");
            y += rowH;
            dl->AddLine(ImVec2(left, y - 4.0f), ImVec2(left + tableW, y - 4.0f), IM_COL32(255, 255, 255, 90), 1.0f);

            char buf[32];
            for (int r = 0; r < kRoleCount; ++r) {
                const Role role = (Role)r;
                const MemberStats& ms = flow.stats.ForRole(role);
                const bool you = (role == flow.lastRole);
                // 帯：読みやすさのために全部の行へ薄い黒、プレイヤーの行は少し明るく
                dl->AddRectFilled(ImVec2(left, y - 2.0f), ImVec2(left + tableW, y + rowH - 4.0f),
                    you ? IM_COL32(255, 255, 255, 40) : IM_COL32(0, 0, 0, 70));

                snprintf(buf, sizeof(buf), you ? "%s  YOU" : "%s", RoleName(role));
                ShadowText(dl, font, size, ImVec2(left + 8.0f, y), RoleColor(role), buf);
                snprintf(buf, sizeof(buf), "%d", ms.kills);
                rightText(c2, y, white, buf);
                snprintf(buf, sizeof(buf), "%d", (int)(ms.damage + 0.5f));
                rightText(c3, y, white, buf);
                snprintf(buf, sizeof(buf), "%d", (int)(ms.healing + 0.5f));
                rightText(c4, y, ms.healing > 0.0f ? IM_COL32(120, 230, 140, 255) : white, buf);
                y += rowH;
            }
            return y + 6.0f;
        }

    } // namespace

    void DrawScreenUI(ImDrawList* dl, World& world, GameFlow& flow, const OverlayView& v)
    {
        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            auto* ui = slot->GetComponent<ScreenUIComponent>();
            if (!ui) continue;

            const ImVec2 imgPos = v.imgPos;
            const float viewWidth = v.width, viewHeight = v.height;
            dl->AddRectFilled(imgPos, ImVec2(imgPos.x + viewWidth, imgPos.y + viewHeight), IM_COL32(0, 0, 0, 110));
            ImFont* font = ImGui::GetFont();

            // Result は行が多いので上から書く。成績の表もあるときは、さらに上から・題名を少し小さく（ボタンが画面の下にはみ出ないように）
            const bool result = ui->showResult && !flow.lastResult.empty();
            const bool table = result && flow.stats.active;
            float y = imgPos.y + viewHeight * (table ? 0.06f : result ? 0.18f : 0.28f);
            CenterText(dl, font, v, ui->title.c_str(), table ? 48.0f : 56.0f, y, IM_COL32(255, 255, 255, 255)); y += table ? 60.0f : 72.0f;
            if (result) y = DrawResult(dl, font, v, flow, y);
            if (table)  y = DrawTeamStats(dl, font, v, flow, y);
            if (!ui->subtitle.empty()) { CenterText(dl, font, v, ui->subtitle.c_str(), 22.0f, y, IM_COL32(200, 200, 200, 255)); y += 40.0f; }

            if (ui->roleSelect && !ui->nextScene.empty()) {
                // ロール選択：ボタン1つの代わりに、3つのロールのボタンを横に並べる（1-3b）。
                // キーボードの 1 / 2 / 3 でも選べる。Enter は今のロール（青いボタン）のまま決定
                const float gap = 24.0f, bh = 56.0f;
                float bw = (viewWidth - gap * (kRoleCount - 1) - 40.0f) / kRoleCount;
                if (bw > 200.0f) bw = 200.0f;
                float x = imgPos.x + (viewWidth - (bw * kRoleCount + gap * (kRoleCount - 1))) * 0.5f;
                int chosen = -1;
                for (int r = 0; r < kRoleCount; ++r, x += bw + gap) {
                    const Role role = (Role)r;
                    const bool current = (role == flow.playerRole);
                    if (current) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(50, 110, 200, 255));
                    ImGui::SetCursorScreenPos(ImVec2(x, y + 10.0f));
                    ImGui::PushID(r);
                    if (ImGui::Button(RoleName(role), ImVec2(bw, bh))) chosen = r;
                    ImGui::PopID();
                    if (current) ImGui::PopStyleColor();
                    // 説明：ボタンの下に、ボタンの幅で折り返して出す
                    dl->AddText(font, 18.0f, ImVec2(x, y + 10.0f + bh + 8.0f), IM_COL32(220, 220, 220, 255), RoleDescription(role), nullptr, bw);
                    if (ImGui::IsKeyPressed('1' + r, false)) chosen = r;
                }
                if (ImGui::IsKeyPressed(0x0D, false)) chosen = (int)flow.playerRole;   // Enter（0x0D = VK_RETURN）
                if (chosen >= 0 && flow.requestedScene.empty()) {
                    flow.playerRole = (Role)chosen;         // 選んだロールを GameFlow に入れる（次の Scene が読む）
                    flow.requestedScene = ui->nextScene;
                }
            }
            else {
                // ボタン（5-5c で 3 つまで）：文字と行き先の Scene の両方が入っているものだけを、横に並べて真ん中にそろえる。
                // Enter は並んだ中の1つ目（Enterでも決定。0x0D = VK_RETURN）。幅は 220px まで、画面が狭ければ縮める
                const std::string* texts[3] = { &ui->buttonText, &ui->button2Text,  &ui->button3Text };
                const std::string* scenes[3] = { &ui->nextScene,  &ui->button2Scene, &ui->button3Scene };
                int shown[3]; int n = 0;
                for (int b = 0; b < 3; ++b)
                    if (!texts[b]->empty() && !scenes[b]->empty()) shown[n++] = b;
                if (n > 0) {
                    const float gap = 16.0f, bh = 44.0f;
                    float bw = (viewWidth - 40.0f - gap * (n - 1)) / n;
                    if (bw > 220.0f) bw = 220.0f;
                    float x = imgPos.x + (viewWidth - (bw * n + gap * (n - 1))) * 0.5f;
                    int chosen = -1;
                    ImGui::PushID(slot.get());
                    for (int k = 0; k < n; ++k, x += bw + gap) {
                        ImGui::SetCursorScreenPos(ImVec2(x, y + 10.0f));
                        ImGui::PushID(k);       // 同じ文字のボタンがあっても区別できるように
                        if (ImGui::Button(texts[shown[k]]->c_str(), ImVec2(bw, bh))) chosen = shown[k];
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                    if (ImGui::IsKeyPressed(0x0D, false)) chosen = shown[0];
                    if (chosen >= 0 && flow.requestedScene.empty()) flow.requestedScene = *scenes[chosen];
                }
            }
            break;   // 画面は1つだけ描く
        }
    }

} // namespace uel
