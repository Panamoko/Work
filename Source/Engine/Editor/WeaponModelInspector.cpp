#include "Engine/Editor/WeaponModelInspector.h"
#include "Engine/Components/SkinnedMeshComponent.h"
#include "Engine/Assets/SkinnedModelCache.h"
#include "Engine/Scene/Entity.h"

#include <imgui.h>
#include <string>

namespace uel {

    namespace {
        // 直前の部品にマウスを乗せたときの説明
        void Hint(const char* text)
        {
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
        }

        // 付ける骨を、同じ Entity の SkinnedMesh が持つ骨の一覧から選ぶ。
        // 戻り値：今の名前の骨がモデルにあるか（無ければ武器は出ないので、注意を出す）
        bool BoneCombo(WeaponModelComponent& wm, const SkinnedMeshComponent& sk, ID3D11Device* device)
        {
            std::shared_ptr<SkinnedRenderModel> model;
            if (!sk.assetPath.empty()) model = GlobalSkinnedCache().GetOrLoad(device, sk.assetPath, sk.animPath);
            const bool ready = model && model->Valid();

            if (ImGui::BeginCombo(u8"付ける骨", wm.boneName.c_str())) {
                if (ready) {
                    const auto& bones = model->Cpu().skeleton.bones;
                    for (int i = 0; i < (int)bones.size(); ++i) {
                        ImGui::PushID(i);       // 同じ名前の骨があっても区別できるように
                        if (ImGui::Selectable(bones[i].name.c_str(), bones[i].name == wm.boneName)) wm.boneName = bones[i].name;
                        ImGui::PopID();
                    }
                }
                ImGui::EndCombo();
            }
            return ready && model->Cpu().skeleton.Find(wm.boneName) >= 0;
        }
    }

    void DrawWeaponModelSection(Entity& e, ID3D11Device* device, bool (*header)(const char*, bool*))
    {
        auto* wm = e.GetComponent<WeaponModelComponent>();
        if (!wm) return;

        ImGui::PushID("cmp_weaponmodel");
        bool removeIt = false;
        const bool open = header(u8"WeaponModel（手に持つ武器）", &removeIt);
        if (removeIt) e.RemoveComponent<WeaponModelComponent>();        // ここから下で wm を使わない
        else if (open) {
            const ImVec4 warn(1.0f, 0.8f, 0.3f, 1.0f);

            char buf[260]; strncpy_s(buf, sizeof(buf), wm->meshPath.c_str(), _TRUNCATE);
            if (ImGui::InputText(u8"武器（GLB）", buf, sizeof(buf))) wm->meshPath = buf;
            if (ImGui::BeginDragDropTarget()) {                         // Asset Browser の GLB をここへドロップ
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("ASSET_GLB"))
                    if (pl->Data) wm->meshPath = static_cast<const char*>(pl->Data);
                ImGui::EndDragDropTarget();
            }
            ImGui::Checkbox(u8"表示##wm", &wm->visible);

            SkinnedMeshComponent* sk = e.GetComponent<SkinnedMeshComponent>();
            if (!sk) ImGui::TextColored(warn, u8"同じ Entity に SkinnedMeshComponent が必要です。");
            else if (!BoneCombo(*wm, *sk, device)) ImGui::TextColored(warn, u8"この骨がモデルにありません（武器は出ません）");

            // ---- 手に持つとき（ほかの人から見た姿）。値を動かすと、その場で Viewport の武器が動く ----
            ImGui::Separator();
            ImGui::TextUnformatted(u8"手に持つとき（骨から見た位置と向き）");
            char hbuf[260]; strncpy_s(hbuf, sizeof(hbuf), wm->healMeshPath.c_str(), _TRUNCATE);
            if (ImGui::InputText(u8"回復中の武器", hbuf, sizeof(hbuf))) wm->healMeshPath = hbuf;
            Hint(u8"回復している間だけ持つ武器。空なら持ち替えない（位置と向きは上の武器と同じ値を使う）");
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("ASSET_GLB"))
                    if (pl->Data) wm->healMeshPath = static_cast<const char*>(pl->Data);
                ImGui::EndDragDropTarget();
            }
            ImGui::DragFloat3(u8"位置##tp", &wm->offsetPos.x, 0.002f, -2.0f, 2.0f, "%.3f");
            Hint(u8"単位は m。Ctrl を押しながらクリックすると、数字を直接入れられる");
            ImGui::DragFloat3(u8"回転##tp", &wm->offsetRot.x, 0.5f, -360.0f, 360.0f, "%.1f");
            ImGui::DragFloat(u8"大きさ", &wm->scale, 0.005f, 0.01f, 10.0f, "%.3f");
            if (ImGui::SmallButton(u8"銃の向き")) { wm->offsetPos = { 0, 0, 0 }; wm->offsetRot = { 0.0f, 90.0f, 90.0f }; }
            Hint(u8"Rifle / Sniper / SupWeapon の初めの値に戻す");
            ImGui::SameLine();
            if (ImGui::SmallButton(u8"レンチの向き")) { wm->offsetPos = { 0, 0, 0 }; wm->offsetRot = { 0.0f, 0.0f, 90.0f }; }
            Hint(u8"Wrench の初めの値に戻す");

            // ---- 一人称のとき（プレイヤー自身の画面）----
            ImGui::Separator();
            ImGui::TextUnformatted(u8"一人称のとき（カメラから見た位置と向き）");
            ImGui::DragFloat3(u8"位置##fp", &wm->fpPos.x, 0.002f, -3.0f, 3.0f, "%.3f");
            Hint(u8"x = 右、y = 上、z = 前（m）");
            ImGui::DragFloat3(u8"回転##fp", &wm->fpRot.x, 0.5f, -360.0f, 360.0f, "%.1f");
            ImGui::DragFloat(u8"反動で下がる量", &wm->fpRecoilBack, 0.002f, 0.0f, 0.5f, "%.3f m");
            ImGui::DragFloat(u8"反動で跳ねる角度", &wm->fpRecoilUp, 0.1f, 0.0f, 45.0f, u8"%.1f 度");
            ImGui::DragFloat(u8"歩きの揺れ", &wm->fpSway, 0.001f, 0.0f, 0.2f, "%.3f m");
            Hint(u8"反動と揺れは Play 中だけ動く");
            if (sk) {
                ImGui::Checkbox(u8"編集中に一人称で見る", &sk->firstPerson);    // SkinnedMesh の「確認用に表示」と同じ値（保存しない）
                Hint(u8"今のエディタのカメラに武器を付けて見せる。調整が終わったら外す");
            }
        }
        ImGui::PopID();
    }

} // namespace uel
