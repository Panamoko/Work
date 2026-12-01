#include "Engine/AI/BehaviorTree.h"
#include <algorithm>
#include <cassert>
#include <cstddef>

namespace uel {

    const char* BTStatusName(BTStatus status)
    {
        switch (status) {
        case BTStatus::Success: return "Success";
        case BTStatus::Failure: return "Failure";
        case BTStatus::Running: return "Running";
        }
        return "?";
    }

    const char* BTAbortModeName(BTAbortMode mode)
    {
        switch (mode) {
        case BTAbortMode::None:          return "None";
        case BTAbortMode::Self:          return "Self";
        case BTAbortMode::LowerPriority: return "LowerPriority";
        case BTAbortMode::Both:          return "Both";
        }
        return "?";
    }

    const char* BTNodeResultName(BTNodeResult result)
    {
        switch (result) {
        case BTNodeResult::None:    return "-";
        case BTNodeResult::Running: return "RUNNING";
        case BTNodeResult::Success: return "SUCCESS";
        case BTNodeResult::Failure: return "FAILURE";
        case BTNodeResult::Aborted: return "ABORTED";
        }
        return "?";
    }

    // ---- BTContext ----
    BTStatus BTContext::Run(const BTNode& child) { return instance.RunNode(child, *this); }
    void BTContext::Abort(const BTNode& child) { instance.AbortNode(child, *this); }
    bool BTContext::CanEnter(const BTNode& child) const { return instance.DecoratorsPass(child, *this); }
    bool BTContext::IsActive(const BTNode& child) const { return instance.IsNodeActive(child.Index()); }

    // ---- BTNode ----
    BTNode& BTNode::AddDecorator(std::unique_ptr<BTDecorator> decorator)
    {
        if (decorator) decorators.push_back(std::move(decorator));
        return *this;
    }

    BTNode& BTNode::AddService(std::unique_ptr<BTService> service)
    {
        if (service) services.push_back(std::move(service));
        return *this;
    }

    BTNode& BTNode::AddChildNode(std::unique_ptr<BTNode> child)
    {
        if (child) children.push_back(std::move(child));
        return *this;
    }

    std::unique_ptr<BTNode> BTNode::RemoveChildNode(int i)
    {
        if (i < 0 || i >= static_cast<int>(children.size())) return nullptr;
        std::unique_ptr<BTNode> out = std::move(children[i]);
        children.erase(children.begin() + i);
        return out;
    }

    // Decorator・Service を消す・並べ替える（AI-7b-2。エディタだけが使う）
    namespace {
        template <class V> bool RemoveAt(V& v, int i)
        {
            if (i < 0 || i >= static_cast<int>(v.size())) return false;
            v.erase(v.begin() + i);
            return true;
        }
        template <class V> bool MoveTo(V& v, int from, int to)
        {
            const int n = static_cast<int>(v.size());
            if (from < 0 || from >= n || to < 0 || to >= n || from == to) return false;
            auto item = std::move(v[from]);
            v.erase(v.begin() + from);
            v.insert(v.begin() + to, std::move(item));
            return true;
        }
    }
    bool BTNode::RemoveDecorator(int i) { return RemoveAt(decorators, i); }
    bool BTNode::RemoveService(int i) { return RemoveAt(services, i); }
    bool BTNode::MoveDecorator(int from, int to) { return MoveTo(decorators, from, to); }
    bool BTNode::MoveService(int from, int to) { return MoveTo(services, from, to); }

    // 子を左右の位置の順に（AI-7b）。同じ x なら今の順を保つ（stable_sort）。
    // 位置の無い子が1つでもあるときは並べ替えない（エディタは開いたときに全部の箱に位置を入れるので、ふつうは起きない）
    bool BTNode::SortChildrenByEditorX()
    {
        for (const auto& c : children) if (!c->hasEditorPos) return false;
        std::vector<const BTNode*> before;
        for (const auto& c : children) before.push_back(c.get());
        std::stable_sort(children.begin(), children.end(),
            [](const std::unique_ptr<BTNode>& a, const std::unique_ptr<BTNode>& b) { return a->editorX < b->editorX; });
        for (size_t i = 0; i < children.size(); ++i) if (children[i].get() != before[i]) return true;
        return false;
    }

    // ---- BehaviorTree ----
    namespace {
        // memory の場所は、どの型でも置けるように区切りをそろえる（8 バイトの値や SIMD の値を置いても壊れない）
        std::uint32_t AlignUp(std::uint32_t v)
        {
            constexpr std::uint32_t a = static_cast<std::uint32_t>(alignof(std::max_align_t));
            return (v + a - 1u) & ~(a - 1u);
        }
    }

    bool BehaviorTree::Finalize(std::string* error)
    {
        nodes.clear();
        services.clear();
        memorySize = 0;
        finalized = false;
        if (!root) {
            if (error) *error = "BehaviorTree '" + name + "': root is empty";
            return false;
        }
        Visit(*root, 0);
        // 形の確かめ（子の数など）。1つでもおかしければ使わない
        for (const BTNode* n : nodes) {
            std::string why;
            if (!n->Validate(why)) {
                if (error) *error = "BehaviorTree '" + name + "': node '" + n->Name() + "' (" + n->TypeName() + "): " + why;
                return false;
            }
        }
        finalized = true;
        return true;
    }

    // 前順（自分 → 子）に番号を付け、memory の場所を決める。表示もこの順に並べると木の形になる
    void BehaviorTree::Visit(BTNode& node, int depth)
    {
        node.index = static_cast<int>(nodes.size());
        node.depth = depth;
        nodes.push_back(&node);
        node.memOffset = memorySize;
        memorySize = AlignUp(memorySize + node.MemorySize());
        for (auto& s : node.services) {
            s->index = static_cast<int>(services.size());
            services.push_back(s.get());
            s->memOffset = memorySize;
            memorySize = AlignUp(memorySize + s->MemorySize());
        }
        for (auto& c : node.children) Visit(*c, depth + 1);
    }

    // ---- BTInstance ----
    void BTInstance::SetTree(std::shared_ptr<const BehaviorTree> newTree)
    {
        assert(!newTree || newTree->IsFinalized());     // Finalize していない木は使えない
        if (newTree && !newTree->IsFinalized()) newTree.reset();
        tree = std::move(newTree);
        memory.assign(tree ? tree->MemorySize() : 0u, 0u);
        nodes.assign(tree ? tree->NodeCount() : 0, NodeState{});
        serviceTimers.assign(tree ? tree->ServiceCount() : 0, 0.0f);
        tickCount = 0;
        if (!tree) return;
        // Service の memory は木をセットしたときに1回だけ初期化する（枝に入るたびには戻さない。戻したいときは OnBecomeRelevant で）
        for (int i = 0; i < tree->ServiceCount(); ++i) {
            const BTService& s = tree->ServiceAt(i);
            if (s.MemorySize() > 0) s.InitMemory(ServiceMemory(s));
        }
    }

    BTStatus BTInstance::Tick(GameContext& game, Blackboard& blackboard, float dt)
    {
        if (!tree || !tree->Root()) return BTStatus::Failure;
        BTContext ctx{ game, blackboard, dt, *this };
        ++tickCount;
        return RunNode(*tree->Root(), ctx);         // 根が終わったら、次の Tick でまた根から入る
    }

    void BTInstance::Stop(GameContext& game, Blackboard& blackboard)
    {
        if (!tree || !tree->Root()) return;
        BTContext ctx{ game, blackboard, 0.0f, *this };
        AbortNode(*tree->Root(), ctx);
    }

    bool BTInstance::IsRunning() const
    {
        return tree && tree->Root() && nodes[tree->Root()->Index()].active;
    }

    void BTInstance::ScheduleServiceTick(int serviceIndex, float seconds)
    {
        if (serviceIndex >= 0 && serviceIndex < static_cast<int>(serviceTimers.size()))
            serviceTimers[serviceIndex] = seconds;
    }

    bool BTInstance::DecoratorsPass(const BTNode& node, const BTContext& ctx) const
    {
        for (const auto& d : node.decorators)
            if (!d->Evaluate(ctx)) return false;
        return true;
    }

    // ノードを1フレーム動かす。Decorator・Service・表示用の状態はここでまとめて扱う（ノードの OnTick は自分の仕事だけを書けばよい）
    BTStatus BTInstance::RunNode(const BTNode& node, BTContext& ctx)
    {
        NodeState& st = nodes[node.index];
        std::uint8_t* mem = NodeMemory(node);
        const bool entering = !st.active;
        if (entering) {
            // 入る前：Decorator が1つでも通らなければ、入らずに Failure（親の Selector は次の子へ進む）
            if (!DecoratorsPass(node, ctx)) {
                st.last = BTNodeResult::Failure;
                return BTStatus::Failure;
            }
            // ノードの memory は入るたびに初めの値へ戻す（前に動いたときの値を引きずらない）
            if (node.MemorySize() > 0) node.InitMemory(mem);
            st.active = true;
            st.last = BTNodeResult::Running;
            node.OnEnter(ctx, mem);
        }
        else {
            // 動いている間：Self の Decorator の条件が成り立たなくなったら、この枝を止めて Failure（Observer Abort: Self）
            for (const auto& d : node.decorators) {
                if (d->AbortsSelf() && !d->Evaluate(ctx)) {
                    AbortNode(node, ctx);
                    return BTStatus::Failure;
                }
            }
        }

        TickServices(node, ctx, entering);
        const BTStatus r = node.OnTick(ctx, mem);
        if (r == BTStatus::Running) {
            st.last = BTNodeResult::Running;
            return r;
        }
        // 終わった：子がまだ動いていたら止め（ふつうは Composite が止めているので、念のため）、Service を外す
        for (const auto& c : node.children)
            if (nodes[c->index].active) AbortNode(*c, ctx);
        CeaseServices(node, ctx);
        st.active = false;
        st.last = (r == BTStatus::Success) ? BTNodeResult::Success : BTNodeResult::Failure;
        return r;
    }

    // 動いている枝を止める。深い所（動いている Task）から順に OnAbort を呼ぶ（UE の AbortTask と同じ向き）
    void BTInstance::AbortNode(const BTNode& node, BTContext& ctx)
    {
        NodeState& st = nodes[node.index];
        if (!st.active) return;
        for (const auto& c : node.children)
            if (nodes[c->index].active) AbortNode(*c, ctx);
        node.OnAbort(ctx, NodeMemory(node));
        CeaseServices(node, ctx);
        st.active = false;
        st.last = BTNodeResult::Aborted;
    }

    // Service：入ったフレームに1回、その後は interval ごと（残り時間の数え方は、AI-2 までの AllyComponent の searchTimer と同じ）。
    // 次の間隔を先に入れてから TickService を呼ぶので、TickService の中で ScheduleServiceTick を呼べば、それが次の間隔になる（AI-3）
    void BTInstance::TickServices(const BTNode& node, BTContext& ctx, bool entering)
    {
        for (const auto& s : node.services) {
            float& timer = serviceTimers[s->index];
            std::uint8_t* mem = ServiceMemory(*s);
            if (entering) {
                s->OnBecomeRelevant(ctx, mem);
                timer = s->Interval();
                s->TickService(ctx, mem);
                continue;
            }
            timer -= ctx.dt;
            if (timer <= 0.0f) {
                timer = s->Interval();
                s->TickService(ctx, mem);
            }
        }
    }

    void BTInstance::CeaseServices(const BTNode& node, BTContext& ctx)
    {
        for (const auto& s : node.services) {
            s->OnCeaseRelevant(ctx, ServiceMemory(*s));
            serviceTimers[s->index] = 0.0f;
        }
    }

} // namespace uel
