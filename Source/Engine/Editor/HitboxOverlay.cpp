#include "Engine/Editor/HitboxOverlay.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/HitboxComponent.h"
#include "Engine/Components/SkinnedMeshComponent.h"
#include "Engine/Assets/SkinnedModelCache.h"
#include "Engine/Physics/BoneHitShapes.h"
#include <cmath>
#include <vector>

using namespace DirectX;

namespace uel {
    namespace {

        const ImU32 kOldBodyCol = IM_COL32(80, 220, 255, 220);     // 今の胴のカプセル（水色）
        const ImU32 kOldHeadCol = IM_COL32(255, 90, 90, 230);      // 今の頭の球（赤）
        const ImU32 kOldDimCol = IM_COL32(200, 200, 200, 80);      // 骨の形があるときの今の形（薄い灰色。比べる用）
        // 骨の形の色。BodyPart の並び（頭・胴・腕・脚）と同じ順
        const ImU32 kPartCols[] = {
            IM_COL32(255, 90, 90, 235),
            IM_COL32(80, 220, 255, 235),
            IM_COL32(255, 210, 70, 235),
            IM_COL32(120, 230, 120, 235),
        };
        constexpr int kPartColCount = sizeof(kPartCols) / sizeof(kPartCols[0]);
        constexpr int kRingSegments = 20;                           // 輪を何本の線で描くか

        // 3D の線を画面へ。片方の端がカメラの後ろなら、カメラのすぐ前の面で切ってから写す（GuideOverlay の ProjectSegment と同じ）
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

        // 線をまとめて描くための入れ物（関数の引数を短くする）
        struct Pen {
            ImDrawList* dl;
            const OverlayView& v;
            XMMATRIX vp;
            void Line(FXMVECTOR a, FXMVECTOR b, ImU32 col) const
            {
                XMFLOAT3 fa, fb; XMStoreFloat3(&fa, a); XMStoreFloat3(&fb, b);
                ImVec2 sa, sb;
                if (ProjectSegment(v, vp, fa, fb, sa, sb)) dl->AddLine(sa, sb, col, 1.5f);
            }
            // 円弧：中心 c・半径 r。点は c + r（cos t・u + sin t・w）。t は t0 から t1 まで（ラジアン）
            void Arc(FXMVECTOR c, FXMVECTOR u, FXMVECTOR w, float r, float t0, float t1, int segments, ImU32 col) const
            {
                XMVECTOR prev = XMVectorAdd(c, XMVectorAdd(XMVectorScale(u, r * std::cos(t0)), XMVectorScale(w, r * std::sin(t0))));
                for (int i = 1; i <= segments; ++i) {
                    const float t = t0 + (t1 - t0) * (float)i / (float)segments;
                    const XMVECTOR p = XMVectorAdd(c, XMVectorAdd(XMVectorScale(u, r * std::cos(t)), XMVectorScale(w, r * std::sin(t))));
                    Line(prev, p, col);
                    prev = p;
                }
            }
        };

        // カプセル：両端の輪（軸に垂直）、軸に沿った4本の線、両端の丸み（半円2つずつ）。a == b なら球（3つの輪）
        void DrawCapsule(const Pen& pen, const XMFLOAT3& a, const XMFLOAT3& b, float r, ImU32 col)
        {
            const float kPi = 3.14159265f;
            const XMVECTOR A = XMLoadFloat3(&a), B = XMLoadFloat3(&b);
            const XMVECTOR ab = XMVectorSubtract(B, A);
            const float len = XMVectorGetX(XMVector3Length(ab));
            const XMVECTOR n = (len > 1e-5f) ? XMVectorScale(ab, 1.0f / len) : XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
            // 軸に垂直な2つの向き u・w
            const XMVECTOR helper = (std::fabs(XMVectorGetY(n)) < 0.9f) ? XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f) : XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
            const XMVECTOR u = XMVector3Normalize(XMVector3Cross(n, helper));
            const XMVECTOR w = XMVector3Cross(n, u);

            if (len <= 1e-5f) {     // 球
                pen.Arc(A, u, w, r, 0.0f, 2.0f * kPi, kRingSegments, col);
                pen.Arc(A, u, n, r, 0.0f, 2.0f * kPi, kRingSegments, col);
                pen.Arc(A, w, n, r, 0.0f, 2.0f * kPi, kRingSegments, col);
                return;
            }
            pen.Arc(A, u, w, r, 0.0f, 2.0f * kPi, kRingSegments, col);
            pen.Arc(B, u, w, r, 0.0f, 2.0f * kPi, kRingSegments, col);
            const XMVECTOR side[4] = { u, XMVectorNegate(u), w, XMVectorNegate(w) };
            for (const XMVECTOR& s : side) pen.Line(XMVectorAdd(A, XMVectorScale(s, r)), XMVectorAdd(B, XMVectorScale(s, r)), col);
            // 両端の丸み：a の側は −n の向き、b の側は +n の向きに膨らむ半円
            const XMVECTOR negN = XMVectorNegate(n);
            pen.Arc(A, u, negN, r, 0.0f, kPi, kRingSegments / 2, col);
            pen.Arc(A, w, negN, r, 0.0f, kPi, kRingSegments / 2, col);
            pen.Arc(B, u, n, r, 0.0f, kPi, kRingSegments / 2, col);
            pen.Arc(B, w, n, r, 0.0f, kPi, kRingSegments / 2, col);
        }

        // 今の形（胴のカプセル＋頭の球。体の中心線に立つ）。前の ViewportPanel.cpp と同じ描き方
        void DrawOldShapes(const Pen& pen, const HitboxComponent& hb, const TransformComponent& t, bool dim)
        {
            const auto ws = hb.GetWorldShapes(t);
            const ImU32 bodyCol = dim ? kOldDimCol : kOldBodyCol;
            const ImU32 headCol = dim ? kOldDimCol : kOldHeadCol;
            DrawCapsule(pen, ws.bodyA, ws.bodyB, ws.bodyR, bodyCol);
            DrawCapsule(pen, ws.headC, ws.headC, ws.headR, headCol);
        }

    } // namespace

    void DrawHitboxOverlay(ImDrawList* dl, World& world, const OverlayView& v, ID3D11Device* device,
        EntityId selected, bool playMode, bool showAll)
    {
        const Pen pen{ dl, v, XMLoadFloat4x4(&v.view) * XMLoadFloat4x4(&v.proj) };
        std::vector<WorldHitCapsule> caps;     // 骨の形（ワールド）。Entity ごとに作り直さず使い回す

        for (const auto& slot : world.Slots()) {
            if (!slot) continue;
            Entity* e = slot.get();
            const bool isSel = (!playMode && e->id == selected);
            if (!showAll && !isSel) continue;
            auto* t = e->GetComponent<TransformComponent>();
            auto* hb = e->GetComponent<HitboxComponent>();
            if (!t || !hb) continue;

            // 骨に付いて動く形（HB-1）。モデルを探すのは表示しているときだけ（GetOrLoad はキーの文字列を作るので、表示しないときは呼ばない）
            bool drewBones = false;
            auto* sk = e->GetComponent<SkinnedMeshComponent>();
            if (sk && !sk->assetPath.empty() && device) {
                auto model = GlobalSkinnedCache().GetOrLoad(device, sk->assetPath, sk->animPath);
                if (model && model->Valid()) {
                    const BoneHitShapeSet& set = GetAutoBoneHitShapes(model->Cpu(), sk->assetPath);
                    if (ComputeWorldHitCapsules(set, sk->boneGlobal, t->GetWorldMatrix(), caps)) {
                        for (const WorldHitCapsule& c : caps) {
                            const int part = (int)c.part;
                            DrawCapsule(pen, c.a, c.b, c.radius, kPartCols[(part >= 0 && part < kPartColCount) ? part : 1]);
                        }
                        drewBones = !caps.empty();
                    }
                }
            }
            DrawOldShapes(pen, *hb, *t, drewBones);
        }
    }

} // namespace uel