#include "Engine/AI/BTNodes.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Scene/World.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/AI/UtilityAI.h"

namespace uel {
    namespace {
        // その子に、LowerPriority（か Both）の Decorator が付いているか
        bool HasLowerPriorityAbort(const BTNode& node)
        {
            for (int i = 0; i < node.DecoratorCount(); ++i)
                if (node.DecoratorAt(i).AbortsLowerPriority()) return true;
            return false;
        }
    }

    // ---- Selector ----
    BTStatus BTSelector::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        Memory& m = Mem<Memory>(mem);
        int start = 0;
        if (m.child >= 0) {
            start = m.child;
            // 優先度の高い（前の）子の条件が成り立ったら、今の子を止めてそちらへ（Observer Abort: LowerPriority）。
            // 調べるのは LowerPriority の Decorator が付いた子だけ（付いていない子は、今の子が終わるまで待つ）
            for (int i = 0; i < m.child; ++i) {
                const BTNode& c = ChildAt(i);
                if (HasLowerPriorityAbort(c) && ctx.CanEnter(c)) {
                    ctx.Abort(ChildAt(m.child));
                    start = i;
                    break;
                }
            }
            m.child = -1;
        }
        for (int i = start; i < ChildCount(); ++i) {
            const BTStatus r = ctx.Run(ChildAt(i));
            if (r == BTStatus::Running) { m.child = i; return r; }
            if (r == BTStatus::Success) return r;
            // Failure：次の子を試す（同じフレームの中で）
        }
        return BTStatus::Failure;
    }

    // ---- Sequence ----
    BTStatus BTSequence::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        Memory& m = Mem<Memory>(mem);
        const int start = (m.child >= 0) ? m.child : 0;
        m.child = -1;
        for (int i = start; i < ChildCount(); ++i) {
            const BTStatus r = ctx.Run(ChildAt(i));
            if (r == BTStatus::Running) { m.child = i; return r; }
            if (r == BTStatus::Failure) return r;
            // Success：次の子へ（同じフレームの中で）
        }
        return BTStatus::Success;
    }

    // ---- SimpleParallel ----
    bool BTSimpleParallel::Validate(std::string& error) const
    {
        if (ChildCount() == 2) return true;
        error = "SimpleParallel needs exactly 2 children (main, background). now " + std::to_string(ChildCount());
        return false;
    }

    BTStatus BTSimpleParallel::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        Memory& m = Mem<Memory>(mem);
        const BTNode& mainNode = ChildAt(0);
        const BTNode& background = ChildAt(1);
        if (!m.mainDone) {
            // メインを先に動かす（AI 仲間では「動く」が先、「撃つ」が後。動いた後の位置から撃つ、今の順番と同じ）
            const BTStatus r = ctx.Run(mainNode);
            if (r == BTStatus::Running) {
                ctx.Run(background);        // 結果は使わない。終わったら、次のフレームにまた最初から入る
                return BTStatus::Running;
            }
            if (finishMode == BTParallelFinishMode::Immediate || !ctx.IsActive(background)) {
                ctx.Abort(background);
                return r;
            }
            m.mainDone = true;              // Delayed：後ろの枝が終わるまで待つ
            m.mainResult = r;
        }
        const BTStatus b = ctx.Run(background);
        return (b == BTStatus::Running) ? BTStatus::Running : m.mainResult;
    }

    // ---- Blackboard の Decorator ----
    bool BTDecorator_Blackboard::CalculateRawCondition(const BTContext& ctx) const
    {
        const Blackboard& bb = ctx.blackboard;
        bool set = false;
        if (key.IsValid() && key.index < bb.KeyCount()) {
            switch (bb.KeyType(key.index)) {
            case BlackboardKeyType::Bool:   set = bb.GetBool(key); break;
            case BlackboardKeyType::Int:    set = bb.GetInt(key) != 0; break;
            case BlackboardKeyType::Float:  set = bb.GetFloat(key) != 0.0f; break;
            case BlackboardKeyType::Vector: set = true; break;
            case BlackboardKeyType::Entity: {
                const EntityId id = bb.GetEntity(key);
                set = id.IsValid() && ctx.game.world.Get(id) != nullptr;       // 消えた相手は generation が合わず nullptr
                break;
            }
            }
        }
        return (query == BTBlackboardQuery::IsSet) ? set : !set;
    }

    // ---- Wait ----
    BTStatus BTTask_Wait::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        Memory& m = Mem<Memory>(mem);
        m.left -= ctx.dt;
        return (m.left <= 0.0f) ? BTStatus::Success : BTStatus::Running;
    }

    // ---- 設定値（AI-6）----
    namespace {
        const char* const kFinishModeNames[] = { "Immediate", "Delayed" };     // BTParallelFinishMode の順
        const char* const kQueryNames[] = { "IsSet", "IsNotSet" };              // BTBlackboardQuery の順
    }

    void BTSimpleParallel::VisitProperties(BTPropertyVisitor& v)
    {
        VisitEnum(v, "finishMode", finishMode, kFinishModeNames);
    }

    void BTDecorator_Blackboard::VisitProperties(BTPropertyVisitor& v)
    {
        v.Key("key", key, 0u);                  // どの型のキーでもよい
        VisitEnum(v, "query", query, kQueryNames);
    }

    // 基本のノードを登録する（AI-6）。種類の名前は各クラスの TypeName() から取る
    void RegisterBuiltinBTNodes(BTNodeRegistry& registry)
    {
        registry.RegisterNode<BTSelector>(u8"Selector：前の子から試し、最初に成功した子を使う");
        registry.RegisterNode<BTSequence>(u8"Sequence：子を順に動かし、全部成功なら成功");
        registry.RegisterNode<BTSimpleParallel>(u8"SimpleParallel：メインと後ろの枝を並べて動かす");
        registry.RegisterNode<BTTask_Wait>(u8"Wait：決まった時間待つ");
        registry.RegisterDecorator<BTDecorator_Blackboard>(u8"Blackboard：キーに値が入っているか");
        RegisterUtilityBTNodes(registry);          // UtilitySelector・UtilityScore（AI-9a）
    }

} // namespace uel
