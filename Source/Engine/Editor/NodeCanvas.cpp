#include "Engine/Editor/NodeCanvas.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace uel {

    void NodeCanvas::Begin(const char* id, ImVec2 sz)
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(30, 32, 36, 255));
        ImGui::BeginChild(id, sz, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
        ImGui::PopStyleColor();
        drawList = ImGui::GetWindowDrawList();
        origin = ImGui::GetCursorScreenPos();
        size = ImGui::GetContentRegionAvail();
        size.x = (std::max)(size.x, 1.0f);
        size.y = (std::max)(size.y, 1.0f);

        // キャンバス全体を1つの見えないボタンにして、マウスを受け取る（左・右・中）
        ImGui::InvisibleButton("##canvas", size,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        ImGuiIO& io = ImGui::GetIO();

        // 全体が入るように合わせる（頼まれていたら。大きくはしすぎない＝最大 100%）
        if (fitPending) {
            fitPending = false;
            const float margin = 30.0f;
            const float w = (std::max)(fitMax.x - fitMin.x, 1.0f);
            const float h = (std::max)(fitMax.y - fitMin.y, 1.0f);
            float z = (std::min)((size.x - margin * 2.0f) / w, (size.y - margin * 2.0f) / h);
            z = (std::max)(minZoom, (std::min)(z, 1.0f));
            zoom = z;
            scroll.x = (size.x - w * zoom) * 0.5f - fitMin.x * zoom;
            scroll.y = (std::max)(margin, (size.y - h * zoom) * 0.5f) - fitMin.y * zoom;
        }

        // クリック：左は押した瞬間。右は「離したときに、画面を動かしていなければ」（右ドラッグで画面を動かせるように）
        clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        rightClicked = hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && !panned;

        // 画面を動かす：右・中ドラッグ、または（許されていれば）左ドラッグ
        if (active) {
            const bool dragL = leftDragPans && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f);
            const bool dragR = ImGui::IsMouseDragging(ImGuiMouseButton_Right, 3.0f);
            const bool dragM = ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f);
            if (dragL || dragR || dragM) {
                scroll.x += io.MouseDelta.x;
                scroll.y += io.MouseDelta.y;
                panned = true;
            }
        }
        if (!ImGui::IsAnyMouseDown()) panned = false;

        // ホイールで拡大縮小（マウスの下の点が動かないように）
        if (hovered && io.MouseWheel != 0.0f) {
            float nz = zoom * ((io.MouseWheel > 0.0f) ? 1.1f : (1.0f / 1.1f));
            nz = (std::max)(minZoom, (std::min)(nz, maxZoom));
            const ImVec2 g = MouseGraph();
            zoom = nz;
            scroll.x = io.MousePos.x - origin.x - g.x * zoom;
            scroll.y = io.MousePos.y - origin.y - g.y * zoom;
        }

        // 背景の方眼（キャンバスの外へはみ出さないように切り取る）
        drawList->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
        const float step = gridStep * zoom;
        if (step > 6.0f) {
            const ImU32 gridCol = IM_COL32(255, 255, 255, 16);
            for (float x = std::fmod(scroll.x, step); x < size.x; x += step)
                drawList->AddLine(ImVec2(origin.x + x, origin.y), ImVec2(origin.x + x, origin.y + size.y), gridCol);
            for (float y = std::fmod(scroll.y, step); y < size.y; y += step)
                drawList->AddLine(ImVec2(origin.x, origin.y + y), ImVec2(origin.x + size.x, origin.y + y), gridCol);
        }
    }

    void NodeCanvas::End()
    {
        drawList->PopClipRect();
        ImGui::EndChild();
    }

    void NodeCanvas::AddText(ImVec2 graphPos, ImU32 col, const char* text, float scale) const
    {
        drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize() * scale * zoom, ToScreen(graphPos), col, text);
    }

    ImVec2 NodeCanvas::TextSize(const char* text, float scale)
    {
        return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * scale, FLT_MAX, 0.0f, text);
    }

} // namespace uel
