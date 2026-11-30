#pragma once
#include "Engine/AI/BehaviorTree.h"

namespace uel {

    // Behavior Tree の、どの AI でも使える基本のノード（AI-2）。名前は UE に合わせた。
    // AI 仲間だけの Task・Service は AI/AllyBehavior に置く。
    // TypeName() の文字列はファイルに書く種類の名前（変えない）。設定値は VisitProperties（AI-6）

    // ---- Selector（UE の BTComposite_Selector）----
    // 子を前から順に試し、最初に Success か Running になった子を使う（全部 Failure なら Failure）。前の子ほど優先度が高い。
    // 前の子に LowerPriority の Decorator が付いていて、後ろの子が動いている間にその条件が成り立ったら、
    // 後ろの子を止めて前の子に入り直す（例：「起こす相手がいる」が成り立ったら、ついて行くのをやめて起こしに行く）
    class BTSelector : public BTComposite {
    public:
        using BTComposite::BTComposite;
        const char* TypeName() const override { return "Selector"; }
    protected:
        struct Memory { int child; };       // 動いている子の番号（-1 = 無し）
        std::uint32_t MemorySize() const override { return sizeof(Memory); }
        void InitMemory(std::uint8_t* mem) const override { Mem<Memory>(mem).child = -1; }
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    };

    // ---- Sequence（UE の BTComposite_Sequence）----
    // 子を前から順に動かし、全部 Success なら Success。1つでも Failure なら、そこで Failure
    class BTSequence : public BTComposite {
    public:
        using BTComposite::BTComposite;
        const char* TypeName() const override { return "Sequence"; }
    protected:
        struct Memory { int child; };
        std::uint32_t MemorySize() const override { return sizeof(Memory); }
        void InitMemory(std::uint8_t* mem) const override { Mem<Memory>(mem).child = -1; }
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    };

    // ---- SimpleParallel（UE の BTComposite_SimpleParallel）----
    // 子は2つ：1つ目がメイン（ふつうは Task）、2つ目が後ろで動く枝。メインが動いている間、後ろの枝も毎フレーム動かし、
    // 後ろの枝が終わったら次のフレームにまた最初から動かす。結果はメインの結果。
    // 例：メイン＝ついて行く、後ろ＝撃つ・回復する（動きながら撃つ）
    enum class BTParallelFinishMode : std::uint8_t {
        Immediate,      // メインが終わったら、後ろの枝を止めてすぐ終わる（UE の既定）
        Delayed,        // メインが終わっても、動いている後ろの枝が終わるまで待つ
    };

    class BTSimpleParallel : public BTComposite {
    public:
        explicit BTSimpleParallel(std::string name = {}, BTParallelFinishMode finishMode = BTParallelFinishMode::Immediate)
            : BTComposite(std::move(name)), finishMode(finishMode) {
        }
        const char* TypeName() const override { return "SimpleParallel"; }
        BTParallelFinishMode FinishMode() const { return finishMode; }
        void VisitProperties(BTPropertyVisitor& v) override;
    protected:
        struct Memory { bool mainDone; BTStatus mainResult; };
        std::uint32_t MemorySize() const override { return sizeof(Memory); }
        void InitMemory(std::uint8_t* mem) const override { Mem<Memory>(mem) = Memory{ false, BTStatus::Failure }; }
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
        bool Validate(std::string& error) const override;
    private:
        BTParallelFinishMode finishMode;
    };

    // ---- Blackboard の Decorator（UE の BTDecorator_Blackboard）----
    // キーに値が入っているか。Entity：相手がいて、まだ World にいる（消えた相手は「入っていない」）、Bool：true、
    // Int・Float：0 でない、Vector：いつも「入っている」（未設定の印をまだ持たない）
    enum class BTBlackboardQuery : std::uint8_t { IsSet, IsNotSet };     // ファイルには名前で書く

    class BTDecorator_Blackboard : public BTDecorator {
    public:
        explicit BTDecorator_Blackboard(std::string name = {}, BlackboardKey key = {}, BTBlackboardQuery query = BTBlackboardQuery::IsSet,
            BTAbortMode abortMode = BTAbortMode::None)
            : BTDecorator(std::move(name), abortMode, false), key(key), query(query) {
        }
        const char* TypeName() const override { return "Blackboard"; }
        BlackboardKey Key() const { return key; }
        BTBlackboardQuery Query() const { return query; }
        void VisitProperties(BTPropertyVisitor& v) override;
    protected:
        bool CalculateRawCondition(const BTContext& ctx) const override;
    private:
        BlackboardKey     key;
        BTBlackboardQuery query;
    };

    // ---- Wait（UE の BTTask_Wait）：決まった時間待って Success ----
    class BTTask_Wait : public BTTask {
    public:
        explicit BTTask_Wait(std::string name = {}, float waitTime = 1.0f) : BTTask(std::move(name)), waitTime(waitTime) {}
        const char* TypeName() const override { return "Wait"; }
        float WaitTime() const { return waitTime; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Float("waitTime", waitTime); }
    protected:
        struct Memory { float left; };
        std::uint32_t MemorySize() const override { return sizeof(Memory); }
        void OnEnter(BTContext& ctx, std::uint8_t* mem) const override { (void)ctx; Mem<Memory>(mem).left = waitTime; }
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        float waitTime;
    };

    // 基本のノードを、種類の名前から作れる表（BTNodeRegistry）に登録する（AI-6。GetBTNodeRegistry が最初に呼ぶ）
    class BTNodeRegistry;
    void RegisterBuiltinBTNodes(BTNodeRegistry& registry);

} // namespace uel
