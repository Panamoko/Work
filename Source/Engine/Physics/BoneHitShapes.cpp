#include "Engine/Physics/BoneHitShapes.h"
#include "Engine/Animation/SkinnedModel.h"
#include "Engine/Animation/AnimationPose.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <Windows.h>    // OutputDebugStringA（作った形を VS の「出力」に出す）

using namespace DirectX;

namespace uel {
    namespace {

        // 骨の行列から拡大を取り除く（向きの3行を長さ 1 にする）。残るのは回転と位置だけ。
        // 一人称のプレイヤーは頭の骨の拡大をほぼ 0 にしている（fpHideBone）が、これで頭の形は位置どおりに残る
        XMMATRIX WithoutScale(const XMFLOAT4X4& m)
        {
            XMMATRIX r = XMLoadFloat4x4(&m);
            for (int i = 0; i < 3; ++i) r.r[i] = XMVector3Normalize(r.r[i]);
            return r;
        }

        // 骨の名前から部位を決める（大文字・小文字は区別しない）。分からなければ胴。
        // 名前で分からないモデル（ボスの calibur は頭の骨が Spine.003）は、HB-4 の Inspector で直す
        BodyPart PartFromName(const std::string& name)
        {
            std::string n = name;
            for (char& c : n) c = (char)std::tolower((unsigned char)c);
            auto has = [&](const char* key) { return n.find(key) != std::string::npos; };
            if (has("head") || has("neck") || has("jaw")) return BodyPart::Head;
            if (has("arm") || has("hand") || has("clavicle") || has("shoulder") || has("finger") || has("thumb") || has("wrist") || has("elbow"))
                return BodyPart::Arm;
            if (has("leg") || has("thigh") || has("calf") || has("knee") || has("foot") || has("toe") || has("shin"))
                return BodyPart::Leg;
            return BodyPart::Torso;
        }

        // 小さい順に並べたときの q（0〜1）の位置の値。v の中身は並べ替わる（nth_element。全部は並べないので速い）
        float Quantile(std::vector<float>& v, float q)
        {
            if (v.empty()) return 0.0f;
            const size_t k = (size_t)std::lround((std::min)((std::max)(q, 0.0f), 1.0f) * (float)(v.size() - 1));
            std::nth_element(v.begin(), v.begin() + k, v.end());
            return v[k];
        }

        // 点の集まりのいちばん長く広がっている向き（主成分分析。3×3 の共分散行列にべき乗法を 32 回）。
        // 腕・脚は骨に沿った向き、胴は縦、腰は左右になる。決まらなければ上向き
        XMVECTOR LongestAxis(const std::vector<XMFLOAT3>& pts, const XMFLOAT3& mean)
        {
            float c[3][3] = {};
            for (const XMFLOAT3& p : pts) {
                const float d[3] = { p.x - mean.x, p.y - mean.y, p.z - mean.z };
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) c[i][j] += d[i] * d[j];
            }
            float v[3] = { 0.3f, 1.0f, 0.2f };      // 始めの向き（ちょうど軸に垂直にならないように、少し斜め）
            for (int it = 0; it < 32; ++it) {
                float w[3];
                for (int i = 0; i < 3; ++i) w[i] = c[i][0] * v[0] + c[i][1] * v[1] + c[i][2] * v[2];
                const float len = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                if (len < 1e-12f) return XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
                for (int i = 0; i < 3; ++i) v[i] = w[i] / len;
            }
            return XMVectorSet(v[0], v[1], v[2], 0.0f);
        }

        // 形を作る本体
        BoneHitShapeSet BuildShapes(const SkinnedModel& model, const BoneHitShapeSettings& settings)
        {
            BoneHitShapeSet out;
            const Skeleton& skel = model.skeleton;
            const int boneCount = (int)skel.bones.size();
            if (boneCount == 0 || model.vertices.empty()) return out;

            // 1) バインドの姿勢（アニメを当てない姿勢）の、骨の行列とスキニングの行列
            LocalPose pose;
            std::vector<XMFLOAT4X4> global, palette;
            SampleLocalPose(skel, nullptr, 0.0f, pose);
            ComputeGlobalPose(skel, pose, global);
            BuildPalette(skel, global, palette);

            // 2) 頂点をスキンしてモデルの空間の位置にし、ウェイトがいちばん大きい骨に分ける（UE の Dominant Weight）
            const size_t vertexCount = model.vertices.size();
            std::vector<XMFLOAT3> pos(vertexCount);
            std::vector<int> owner(vertexCount, -1);
            std::vector<int> count(boneCount, 0);
            int total = 0;
            for (size_t i = 0; i < vertexCount; ++i) {
                const SkinnedVertex& v = model.vertices[i];
                const XMVECTOR p = XMLoadFloat3(&v.position);
                XMVECTOR acc = XMVectorZero();
                float sum = 0.0f, bestW = 0.0f;
                int best = -1;
                for (int k = 0; k < 4; ++k) {
                    const uint32_t joint = v.bones[k];     // skeleton.joints の番号
                    const float w = v.weights[k];
                    if (!(w > 0.0f) || joint >= palette.size()) continue;
                    acc = XMVectorAdd(acc, XMVectorScale(XMVector3TransformCoord(p, XMLoadFloat4x4(&palette[joint])), w));
                    sum += w;
                    if (w > bestW) { bestW = w; best = skel.joints[joint].bone; }
                }
                if (best < 0 || best >= boneCount || sum <= 0.0f) continue;
                XMStoreFloat3(&pos[i], XMVectorScale(acc, 1.0f / sum));
                owner[i] = best;
                ++count[best];
                ++total;
            }
            if (total == 0) return out;

            // 3) 頂点の少ない骨（指・つま先など）を親にまとめる（UE の Min Bone Size）。
            //    子は親より後ろに並んでいるので、後ろから回ると、子の頂点が先に親へ集まる（指 → 手 → …）
            const int minCount = (std::max)(1, (int)std::ceil(settings.minVertexShare * (float)total));
            std::vector<int> target(boneCount);
            for (int b = 0; b < boneCount; ++b) target[b] = b;
            for (int b = boneCount - 1; b >= 0; --b) {
                const int parent = skel.bones[b].parent;
                if (count[b] < minCount && parent >= 0) { count[parent] += count[b]; count[b] = 0; target[b] = parent; }
            }
            // まとめた先を、残った骨までたどる（親は自分より前にあるので、前から回れば親の行き先はもう決まっている）
            for (int b = 0; b < boneCount; ++b) if (target[b] != b) target[b] = target[target[b]];

            // 4) 頂点を、まとめた先の骨の空間（拡大を取り除いた空間）へ移す
            std::vector<XMFLOAT4X4> toBone(boneCount);
            for (int b = 0; b < boneCount; ++b)
                XMStoreFloat4x4(&toBone[b], XMMatrixInverse(nullptr, WithoutScale(global[b])));
            std::vector<std::vector<XMFLOAT3>> local(boneCount);
            for (size_t i = 0; i < vertexCount; ++i) {
                if (owner[i] < 0) continue;
                const int b = target[owner[i]];
                XMFLOAT3 lp;
                XMStoreFloat3(&lp, XMVector3TransformCoord(XMLoadFloat3(&pos[i]), XMLoadFloat4x4(&toBone[b])));
                local[b].push_back(lp);
            }

            // 5) 骨ごとにカプセルで囲む：軸を決めて、軸に沿った長さと、軸からの距離（太さ）を決める。
            //    どちらも「coverage の割合の頂点が入る」値にする（とがった所・飛び出した頂点で大きくなりすぎない）
            //    軸の候補は「頂点がいちばん長く並ぶ向き（PCA）」と「骨から子の骨への向き」（UE の Physics Asset と同じ）。
            //    頂点の少ないモデルでは、頂点が関節の輪に集まり、PCA が輪の面の向きを選んでしまうことがある。
            //    だから候補ごとに囲んでみて、いちばん体積の小さい（ぴったり包む）カプセルを選ぶ
            const float hi = 0.5f + 0.5f * settings.coverage;     // 0.9 なら、軸に沿って 5%〜95% の範囲
            std::vector<float> along, across;
            struct Fit { float s0, s1, r, volume; };
            for (int b = 0; b < boneCount; ++b) {
                const std::vector<XMFLOAT3>& pts = local[b];
                if (pts.size() < 4) continue;                       // 少なすぎて形にならない（根の骨など）

                XMFLOAT3 mean{ 0, 0, 0 };
                for (const XMFLOAT3& p : pts) { mean.x += p.x; mean.y += p.y; mean.z += p.z; }
                const float inv = 1.0f / (float)pts.size();
                mean.x *= inv; mean.y *= inv; mean.z *= inv;
                const XMVECTOR m = XMLoadFloat3(&mean);

                // ある軸で囲んだときのカプセル
                auto fitAlong = [&](XMVECTOR axis) {
                    along.clear(); across.clear();
                    for (const XMFLOAT3& p : pts) {
                        const XMVECTOR d = XMVectorSubtract(XMLoadFloat3(&p), m);
                        const float s = XMVectorGetX(XMVector3Dot(d, axis));
                        along.push_back(s);
                        across.push_back(XMVectorGetX(XMVector3Length(XMVectorSubtract(d, XMVectorScale(axis, s)))));
                    }
                    const float sMin = Quantile(along, 1.0f - hi);
                    const float sMax = Quantile(along, hi);
                    Fit f;
                    f.r = (std::max)(Quantile(across, settings.coverage), 1e-4f);
                    // 両端は半球で丸くなるので、線の両端は半径の分だけ内側。短すぎる（太さの2倍より短い）なら球
                    f.s0 = sMin + f.r; f.s1 = sMax - f.r;
                    if (f.s0 > f.s1) f.s0 = f.s1 = 0.5f * (sMin + sMax);
                    const float len = f.s1 - f.s0;
                    f.volume = f.r * f.r * (len + 4.0f / 3.0f * f.r);  // π は比べるだけなので省く
                    return f;
                    };

                XMVECTOR axis = LongestAxis(pts, mean);
                Fit best = fitAlong(axis);
                const XMMATRIX toB = XMLoadFloat4x4(&toBone[b]);
                for (int c = b + 1; c < boneCount; ++c) {           // 子は親より後ろに並んでいる
                    if (skel.bones[c].parent != b) continue;
                    const XMFLOAT4X4& gc = global[c];
                    const XMVECTOR childPos = XMVector3TransformCoord(XMVectorSet(gc._41, gc._42, gc._43, 1.0f), toB);
                    if (XMVectorGetX(XMVector3LengthSq(childPos)) < 1e-8f) continue;   // 同じ位置の子は向きが無い
                    const XMVECTOR dir = XMVector3Normalize(childPos);  // 骨の空間なので、骨の位置は原点
                    const Fit f = fitAlong(dir);
                    if (f.volume < best.volume) { best = f; axis = dir; }
                }

                BoneHitShape sh;
                sh.bone = b;
                XMStoreFloat3(&sh.a, XMVectorAdd(m, XMVectorScale(axis, best.s0)));
                XMStoreFloat3(&sh.b, XMVectorAdd(m, XMVectorScale(axis, best.s1)));
                sh.radius = best.r;
                sh.part = PartFromName(skel.bones[b].name);
                sh.vertexCount = (int)pts.size();
                out.shapes.push_back(sh);
            }
            return out;
        }

        // 作った形を VS の「出力」に出す（モデルごとに1回だけ）
        void LogShapes(const SkinnedModel& model, const BoneHitShapeSet& set, const std::string& label)
        {
            char line[256];
            std::snprintf(line, sizeof(line), "[Hitbox] %s: %d shapes (bones %d, vertices %d)\n",
                label.c_str(), (int)set.shapes.size(), (int)model.skeleton.bones.size(), (int)model.vertices.size());
            OutputDebugStringA(line);
            for (const BoneHitShape& sh : set.shapes) {
                const float dx = sh.b.x - sh.a.x, dy = sh.b.y - sh.a.y, dz = sh.b.z - sh.a.z;
                std::snprintf(line, sizeof(line), "[Hitbox]   %-24s %-5s verts %4d  radius %.3f  length %.3f\n",
                    model.skeleton.bones[sh.bone].name.c_str(), BodyPartName(sh.part), sh.vertexCount, sh.radius,
                    std::sqrt(dx * dx + dy * dy + dz * dz));
                OutputDebugStringA(line);
            }
        }

    } // namespace

    const char* BodyPartName(BodyPart p)
    {
        switch (p) {
        case BodyPart::Head:  return "Head";
        case BodyPart::Torso: return "Torso";
        case BodyPart::Arm:   return "Arm";
        case BodyPart::Leg:   return "Leg";
        }
        return "?";
    }

    const BoneHitShapeSet& GetAutoBoneHitShapes(const SkinnedModel& model, const std::string& label)
    {
        // モデルの住所ごとに覚える。モデルは SkinnedModelCache がアプリの終わりまで持つので、住所は変わらない
        // （RenderSystem の MuzzleOf と同じ考え方）
        static std::unordered_map<const SkinnedModel*, BoneHitShapeSet> cache;
        auto it = cache.find(&model);
        if (it != cache.end()) return it->second;

        BoneHitShapeSet set = BuildShapes(model, BoneHitShapeSettings{});
        LogShapes(model, set, label);
        return cache.emplace(&model, std::move(set)).first->second;
    }

    bool ComputeWorldHitCapsules(const BoneHitShapeSet& set, const std::vector<XMFLOAT4X4>& boneGlobal,
        const XMFLOAT4X4& entityWorld, std::vector<WorldHitCapsule>& out)
    {
        out.clear();
        if (set.shapes.empty()) return false;

        const XMMATRIX world = XMLoadFloat4x4(&entityWorld);
        // 半径に掛ける拡大：Entity の行列の向きの3行の長さの、いちばん大きいもの
        // （拡大は縦・横・奥でそろっている前提。今の HitboxComponent も scale.y だけを見ている）
        float scale = 0.0f;
        for (int i = 0; i < 3; ++i) scale = (std::max)(scale, XMVectorGetX(XMVector3Length(world.r[i])));

        out.reserve(set.shapes.size());
        for (const BoneHitShape& sh : set.shapes) {
            if (sh.bone < 0 || sh.bone >= (int)boneGlobal.size()) { out.clear(); return false; }   // 骨の行列がまだ無い・別のモデル
            const XMMATRIX m = WithoutScale(boneGlobal[sh.bone]) * world;
            WorldHitCapsule c;
            XMStoreFloat3(&c.a, XMVector3TransformCoord(XMLoadFloat3(&sh.a), m));
            XMStoreFloat3(&c.b, XMVector3TransformCoord(XMLoadFloat3(&sh.b), m));
            c.radius = sh.radius * scale;
            c.part = sh.part;
            c.bone = sh.bone;
            out.push_back(c);
        }
        return true;
    }

} // namespace uel