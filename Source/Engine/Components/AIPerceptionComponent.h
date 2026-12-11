// 【どこへ】Components/AIPerceptionComponent.h の中身を全部消して、下を全部貼る（ファイル全体の差し替え）。
// 変えた所は「AI-8b」と書いたコメントの付いた行（設定3つ・RecentNoises・ReadStimuli・KnowIfEnemy・覚えておく値3つ）。ほかは今のファイルと同じ。
// ===== ここから下を貼る =====
#pragma once
#include "Engine/Components/Component.h"
#include "Engine/Scene/EntityId.h"
#include <DirectXMath.h>
#include <cstdint>
#include <memory>
#include <vector>

namespace uel {
    struct GameContext;

    // どの感覚で知ったか（UE の AISense）。AI-8a で視覚、AI-8b で聞く・攻撃された
    enum class AISense : std::uint8_t { Sight, Hearing, Damage };
    const char* AISenseName(AISense sense);

    // 知っている相手1人ぶん（UE の FActorPerceptionInfo の小さい版）
    struct PerceivedActor {
        EntityId id;
        DirectX::XMFLOAT3 lastKnownPos{ 0.0f, 0.0f, 0.0f };    // 最後に知った位置（見えている間は、調べるたびに今の位置）
        float   age = 0.0f;             // 最後に知ってからの秒数（見えている間は 0）
        bool    visible = false;        // 今見えている
        AISense sense = AISense::Sight; // 最後に知った感覚
    };

    // AI の Perception（AI-8a。UE の AIPerceptionComponent）。AI が「周りの敵を知っているか」を持つ。
    //
    // 作り：
    //   ・自分の Update は持たない。持ち主（AllyComponent。UE の AIController）が、判断（Behavior Tree）より先に Tick を呼ぶ。
    //     だから「このフレームの判断は、このフレームに知ったことを使う」がいつも成り立つ（Component の並び順に左右されない）。
    //   ・AllyComponent は、この部品が無ければ Play の始めに自分で付ける（UE で AIController が自分の PerceptionComponent を作るのと同じ）。
    //     値を変えたいときは Prefab にこの部品を付けて直す（Inspector と保存は AI-8d）。
    //   ・視覚（UE の AISenseConfig_Sight）：見える距離・見失う距離（見えている相手は少し遠くまで追える）・視野の角度（体の向きが真ん中）・
    //     近くは向きに関係なく気づく距離（UE の AutoSuccessRangeFromLastSeenLocation に近い）。見えるかは壁を調べる線（AllyQueries の CanSee。
    //     弾と同じ線）で決める。
    //   ・軽くするため：調べるのは updateInterval ごと。距離と角度で入らない相手には線を飛ばさない。1回に飛ばす線は maxTracesPerUpdate 本まで
    //     （UE の MaxTracesPerTick）で、調べきれなかった相手は前の結果のまま次に回す（順番に回す）。
    //   ・覚えておく：見えなくなっても maxAge 秒は「最後に知った位置」を覚えておく（UE の MaxAge）。倒れた・消えた相手はすぐ忘れる。
    //   ・Entity は EntityId で持つ（World::Clone で壊れない。消えた相手は generation で分かる）。
    // AI-8a では知るだけで、AI 仲間の判断には使わない（動きは前と同じ）。判断に使うのは AI-8c
    class AIPerceptionComponent : public Component {
    public:
        std::unique_ptr<Component> Clone() const override { return std::make_unique<AIPerceptionComponent>(*this); }

        // ---- 視覚の設定 ----
        float sightRadius = 30.0f;          // この距離（m。水平）より近く、視野の中なら見える
        float loseSightRadius = 35.0f;      // 見えている相手は、この距離までは見え続ける（境目で見えたり見えなかったりしない）
        float peripheralAngle = 140.0f;     // 視野の角度（度。全体。140 なら正面から左右 70 度）
        float nearRadius = 3.0f;            // この距離より近ければ、向きに関係なく気づく（壁は見る）
        float maxAge = 5.0f;                // 見えなくなってから覚えておく時間（秒）
        float updateInterval = 0.2f;        // 調べる間隔（秒）
        int   maxTracesPerUpdate = 4;       // 1回に調べる線の本数の上限

        // ---- 聞く・攻撃された の設定（AI-8b。UE の AISenseConfig_Hearing / AISenseConfig_Damage）----
        float hearingRange = 30.0f;         // この距離（m）より近い音が聞こえる（音の大きさ loudness を掛ける）
        bool  useHearing = true;            // 音で敵を知る（味方の銃声で、撃たれている敵を知る）
        bool  useDamage = true;             // 攻撃されて、攻撃した敵を知る（後ろにいても）

        // 1フレーム進める。eye は目の位置、yawDeg は体の向き（度。Transform の rotationEuler.y）。持ち主が判断より先に呼ぶ
        void Tick(GameContext& ctx, const DirectX::XMFLOAT3& eye, float yawDeg);
        // 全部忘れる（戦闘不能になったとき）
        void Forget();

        // 知っている相手（表示と、AI-8c の判断が読む）
        const std::vector<PerceivedActor>& Known() const { return known; }
        const PerceivedActor* Find(EntityId id) const;
        bool IsVisible(EntityId id) const { const PerceivedActor* p = Find(id); return p && p->visible; }
        // 知っているが今は見えていない相手のうち、いちばん新しく知った相手（いなければ nullptr。AI-8c）。
        // 止まっている AI がそちらを向いて、音・攻撃で知った敵を目で確かめるのに使う
        const PerceivedActor* NewestUnseen() const;

        // 表示用：最後に調べたときの目の位置と向き
        const DirectX::XMFLOAT3& LastEye() const { return lastEye; }
        float LastYaw() const { return lastYaw; }

        // 表示用：最近聞こえた音（場所と、聞いてからの秒数。AI-8b）。F3 の輪に使う
        struct HeardNoise { DirectX::XMFLOAT3 location; float age; };
        const std::vector<HeardNoise>& RecentNoises() const { return recentNoises; }

    private:
        PerceivedActor* FindMutable(EntityId id);
        // まだ読んでいない出来事（AI/AIStimulus）を読んで、聞こえた音・攻撃された相手を知る（AI-8b）
        void ReadStimuli(GameContext& ctx, const DirectX::XMFLOAT3& ear);
        // id が狙える敵なら「知っている」にする（見えていない相手の位置と時間を新しくする。AI-8b）
        void KnowIfEnemy(GameContext& ctx, EntityId id, AISense sense);

        std::vector<PerceivedActor> known;
        std::vector<EntityId> candidates;   // 調べる相手（距離と角度に入った敵）。毎回作り直すが、入れ物は使い回す
        float timer = 0.0f;                 // 次に調べるまで（0 なら次の Tick ですぐ）
        int   traceCursor = 0;              // 線を飛ばす順番（調べきれなかった相手を、次の回に先に調べる）
        DirectX::XMFLOAT3 lastEye{ 0.0f, 0.0f, 0.0f };
        float lastYaw = 0.0f;
        // 出来事を読んだ所（AI-8b）
        std::uint32_t lastStimulus = 0;         // 最後に読んだ出来事の番号
        bool          stimulusReady = false;    // false：次の Tick で「今の最新の番号」から読み始める（前の Play の出来事を聞かない）
        std::vector<HeardNoise> recentNoises;   // 表示用（1 秒で消す。8 個まで）
    };

} // namespace uel
