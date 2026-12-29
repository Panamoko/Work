#pragma once
#include <DirectXMath.h>
#include <cstdint>
#include <string>
#include <vector>

namespace uel {
    struct SkinnedModel;

    // 当たり判定の部位（HB-1）。HB-3 でダメージの倍率に使い、HB-4 で番号のまま保存するので、並び順を変えない（増やすときは末尾）
    enum class BodyPart : uint8_t { Head, Torso, Arm, Leg };
    const char* BodyPartName(BodyPart p);

    // 骨1本に付くカプセル（UE の Physics Asset の Body に当たる）。
    // a・b は「骨の空間」の点。ただし骨の行列から拡大を取り除いた空間（SUP・ATK・TANK の骨は 1.8 倍になっているため。
    // RenderSystem の WeaponWorldOnBone と同じ考え方）。長さの単位はモデルの空間と同じ。a == b なら球
    struct BoneHitShape {
        int bone = -1;                      // skeleton.bones の番号
        DirectX::XMFLOAT3 a{ 0, 0, 0 };
        DirectX::XMFLOAT3 b{ 0, 0, 0 };
        float radius = 0.0f;
        BodyPart part = BodyPart::Torso;
        int vertexCount = 0;                // 形を作るのに使った頂点の数（確かめる用）
    };

    // 1つのモデルの形の一覧（UE の Physics Asset）。モデルごとに1つで、同じモデルを使う Entity は全部これを共有する
    struct BoneHitShapeSet {
        std::vector<BoneHitShape> shapes;
    };

    // 自動で作るときの設定（UE で Physics Asset を作るときの「Min Bone Size」「Vertex Weighting」に当たる）
    struct BoneHitShapeSettings {
        float minVertexShare = 0.01f;   // 頂点の数がモデル全体のこの割合より少ない骨は、親の骨にまとめる（指・つま先など）
        float coverage = 0.9f;          // 太さは「この割合の頂点が入る距離」。いちばん遠い頂点に合わせると、とがった所で太くなりすぎる
    };

    // モデルの形を自動で作る（バインドの姿勢の頂点を、ウェイトがいちばん大きい骨に分けて、骨ごとにカプセルで囲む）。
    // モデルごとに1回だけ作って覚える（2回目からは作らない）。label は VS の「出力」に出す名前（モデルのパス）
    const BoneHitShapeSet& GetAutoBoneHitShapes(const SkinnedModel& model, const std::string& label);

    // ワールドのカプセル（毎フレーム、骨の行列から作る）
    struct WorldHitCapsule {
        DirectX::XMFLOAT3 a{ 0, 0, 0 };
        DirectX::XMFLOAT3 b{ 0, 0, 0 };
        float radius = 0.0f;
        BodyPart part = BodyPart::Torso;
        int bone = -1;
    };

    // 形をワールドへ移す：骨の行列（拡大を取り除く）× Entity のワールド行列。
    // boneGlobal は SkinnedMeshComponent::boneGlobal（AnimationSystem が書く。モデルの空間）。
    // 骨の行列がまだ無い（AnimationSystem が1回も動いていない・骨の数が合わない）なら false（out は空）
    bool ComputeWorldHitCapsules(const BoneHitShapeSet& set, const std::vector<DirectX::XMFLOAT4X4>& boneGlobal,
        const DirectX::XMFLOAT4X4& entityWorld, std::vector<WorldHitCapsule>& out);

} // namespace uel