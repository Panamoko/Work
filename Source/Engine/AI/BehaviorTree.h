#pragma once
#include "Engine/AI/Blackboard.h"
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace uel {
    struct GameContext;
    class BTNode;
    class BTInstance;
    class BehaviorTree;

    // Behavior Tree の Runtime（AI-2。UE の BehaviorTree / BehaviorTreeComponent に当たる）。
    //
    // 形（UE に合わせた）：
    //   ・ノード（BTNode）：Composite（Selector / Sequence / SimpleParallel。子を持つ）と Task（実際の行動。葉）。
    //   ・ノードに付ける物：Decorator（入ってよいかの条件。条件が変わったら動いている枝を止める＝Observer Abort）と
    //     Service（その枝が動いている間、決まった間隔で動く。Blackboard に書くのに使う）。
    //   ・結果は Success / Failure / Running（まだ続いている）。
    //
    // 木（BehaviorTree）と、動いている状態（BTInstance）を分ける（UE の Node Memory と同じ）：
    //   ・木はアセット。AI が何人いても1つを共用する（shared_ptr<const BehaviorTree>）。ノードは const のまま動く。
    //   ・AI ごとに変わる値（今どの子を動かしているか・待ちの残り時間など）は、BTInstance の memory（バイト列）に置く。
    //     ノードは MemorySize() で自分の分の大きさを言い、Finalize が場所（offset）を決める。
    //     memory の中身は「ただの値」（trivially copyable）に限る。だから World::Clone（Play 開始）で BTInstance を
    //     普通にコピーしても壊れない。Entity は EntityId で持つ（ポインタは持たない）。
    //
    // 1フレームの動かし方（UE 方式の簡易版。CLAUDE.md 12章でユーザーが選んだ）：
    //   ・毎フレーム、根から「今動いている枝」だけをたどる。Composite は動いている子を覚えていて、そこから続ける
    //     （終わった子・まだ入っていない子は触らない）。動いている Task は毎フレーム OnTick が呼ばれる。
    //   ・Service は、付いたノードが動いている間だけ、interval ごとに TickService が呼ばれる（入った瞬間にも1回）。
    //   ・Decorator の条件は、動いている枝の上にあるもの（Self）と、Selector の中で今より前の子に付いたもの（LowerPriority）
    //     を毎フレーム調べる。条件が変わったら、動いている枝を止めて（OnAbort）選び直す。
    //     UE は Blackboard の値が変わったときだけ調べる（通知）が、結果は同じ。通知の仕組みは後で（Blackboard の
    //     GetChangeCount が使える）。
    //   ・根が Success / Failure で終わったら、次のフレームに根からやり直す（UE と同じく、木はくり返し動く）。
    enum class BTStatus : std::uint8_t { Success, Failure, Running };

    // Decorator の「条件が変わったら何を止めるか」（UE の Observer Aborts）。ファイルには名前（BTAbortModeName）で書く
    //   None          ：止めない（入るときに1回だけ調べる）
    //   Self          ：この Decorator の付いた枝が動いている間に条件が成り立たなくなったら、その枝を止める
    //   LowerPriority ：Selector の中で、後ろの（優先度の低い）子が動いている間に条件が成り立ったら、それを止めてこの枝に入る
    //   Both          ：両方
    enum class BTAbortMode : std::uint8_t { None, Self, LowerPriority, Both };

    // 表示用：ノードの最後の結果（AI Debugger で、動いている枝と、終わった枝の結果を見るため）
    enum class BTNodeResult : std::uint8_t { None, Running, Success, Failure, Aborted };

    const char* BTStatusName(BTStatus status);
    const char* BTAbortModeName(BTAbortMode mode);
    const char* BTNodeResultName(BTNodeResult result);

    // ノード・Decorator・Service が動くときに受け取るもの（UE の UBehaviorTreeComponent& OwnerComp に当たる）
    struct BTContext {
        GameContext& game;          // その AI の Entity（game.self）と World
        Blackboard& blackboard;    // その AI の Blackboard
        float        dt;            // このフレームの時間（秒）
        BTInstance& instance;      // 動いている状態（ノードの memory）

        // Composite が子を動かす・止めるときに使う（Decorator と Service の扱いはこの中でまとめて行う）
        BTStatus Run(const BTNode& child);
        void     Abort(const BTNode& child);
        // 子に入ってよいか（子に付いた Decorator が全部通るか）
        bool     CanEnter(const BTNode& child) const;
        // 子が今動いているか
        bool     IsActive(const BTNode& child) const;
    };

    // ---- ノードの設定値の一覧（AI-6。UE の UPROPERTY によるリフレクションの小さい版）----
    // ノード・Decorator・Service は、自分の設定値を VisitProperties でこの Visitor に1つずつ見せる。
    // 保存（Serialization/BehaviorTreeSerializer）・読み込み・エディタ（AI-7）が同じ一覧を使うので、設定値を足すときは
    // VisitProperties に1行足すだけでよい（保存の形を別に書かない）。
    // 見せた値は Visitor が読み書きする（保存のときは読むだけ、読み込みのときは書き換える）。
    class BTPropertyVisitor {
    public:
        virtual ~BTPropertyVisitor() = default;
        virtual void Float(const char* name, float& value) = 0;
        virtual void Int(const char* name, int& value) = 0;
        virtual void Bool(const char* name, bool& value) = 0;
        // 列挙：ファイルには名前（names[value]）で書く。並び順を変えても古いファイルが読める
        virtual void Enum(const char* name, int& value, const char* const* names, int count) = 0;
        // Blackboard のキー：ファイルにはキーの名前で書く。読み込むときは、その木の Blackboard の一覧から番号を引く。
        // allowedTypes は使えるキーの型（1 << BlackboardKeyType の和。0 ならどの型でもよい）。違う型のキーならエラー
        virtual void Key(const char* name, BlackboardKey& key, unsigned allowedTypes) = 0;
    };

    // 列挙を Enum で見せるための手伝い（enum class の値を int に直して渡す）
    template <class E, int N>
    void VisitEnum(BTPropertyVisitor& v, const char* name, E& value, const char* const (&names)[N])
    {
        int i = static_cast<int>(value);
        v.Enum(name, i, names, N);
        if (i >= 0 && i < N) value = static_cast<E>(i);
    }

    // Blackboard のキーの型を、Key の allowedTypes の形にする（例：BTKeyType(BlackboardKeyType::Entity)）
    constexpr unsigned BTKeyType(BlackboardKeyType t) { return 1u << static_cast<unsigned>(t); }

    // ---- Decorator（UE の UBTDecorator）：ノードに入ってよいかの条件 ----
    // 状態を持たない（memory 無し）。条件は CalculateRawCondition に書き、inverse で反対にできる
    class BTDecorator {
    public:
        explicit BTDecorator(std::string name = {}, BTAbortMode abortMode = BTAbortMode::None, bool inverse = false)
            : name(std::move(name)), abortMode(abortMode), inverse(inverse) {
        }
        virtual ~BTDecorator() = default;

        const std::string& Name() const { return name; }
        BTAbortMode AbortMode() const { return abortMode; }
        bool IsInversed() const { return inverse; }
        virtual const char* TypeName() const = 0;       // 種類の名前（保存に使う。変えない）

        // 木を作るとき・読み込むときだけ使う（Finalize の後は変えない）
        void SetName(std::string n) { name = std::move(n); }
        void SetAbortMode(BTAbortMode m) { abortMode = m; }
        void SetInversed(bool b) { inverse = b; }
        // この種類だけの設定値（AI-6）。名前・止め方・反対にするかは、全部の Decorator に共通なので保存する側が扱う
        virtual void VisitProperties(BTPropertyVisitor& v) { (void)v; }

        bool Evaluate(const BTContext& ctx) const { return CalculateRawCondition(ctx) != inverse; }
        bool AbortsSelf() const { return abortMode == BTAbortMode::Self || abortMode == BTAbortMode::Both; }
        bool AbortsLowerPriority() const { return abortMode == BTAbortMode::LowerPriority || abortMode == BTAbortMode::Both; }

    protected:
        virtual bool CalculateRawCondition(const BTContext& ctx) const = 0;

    private:
        std::string name;
        BTAbortMode abortMode;
        bool        inverse;
    };

    // ---- Service（UE の UBTService）：付いたノードが動いている間、interval 秒ごとに動く ----
    // 入った瞬間に OnBecomeRelevant → TickService、その後 interval ごとに TickService、出るときに OnCeaseRelevant
    class BTService {
    public:
        explicit BTService(std::string name = {}, float interval = 0.5f) : name(std::move(name)), interval(interval) {}
        virtual ~BTService() = default;

        const std::string& Name() const { return name; }
        float Interval() const { return interval; }
        int Index() const { return index; }             // 木の中の番号（Finalize で決まる）
        virtual const char* TypeName() const = 0;       // 種類の名前（保存に使う。変えない）

        // 木を作るとき・読み込むときだけ使う（Finalize の後は変えない）
        void SetName(std::string n) { name = std::move(n); }
        void SetInterval(float seconds) { interval = seconds; }
        // この種類だけの設定値（AI-6）。名前と間隔は、全部の Service に共通なので保存する側が扱う
        virtual void VisitProperties(BTPropertyVisitor& v) { (void)v; }

        virtual std::uint32_t MemorySize() const { return 0; }
        virtual void InitMemory(std::uint8_t* mem) const { (void)mem; }

        virtual void OnBecomeRelevant(BTContext& ctx, std::uint8_t* mem) const { (void)ctx; (void)mem; }
        virtual void TickService(BTContext& ctx, std::uint8_t* mem) const = 0;
        virtual void OnCeaseRelevant(BTContext& ctx, std::uint8_t* mem) const { (void)ctx; (void)mem; }

    protected:
        template <class T> static T& Mem(std::uint8_t* mem) { return *std::launder(reinterpret_cast<T*>(mem)); }

    private:
        friend class BehaviorTree;
        friend class BTInstance;
        std::string   name;
        float         interval;
        int           index = -1;
        std::uint32_t memOffset = 0;
    };

    // ---- ノード（UE の UBTNode）----
    class BTNode {
    public:
        explicit BTNode(std::string name = {}) : name(std::move(name)) {}
        virtual ~BTNode() = default;
        BTNode(const BTNode&) = delete;
        BTNode& operator=(const BTNode&) = delete;

        const std::string& Name() const { return name; }
        virtual const char* TypeName() const = 0;       // 種類の名前（保存に使う。変えない）

        // 木を作るとき・読み込むときだけ使う（Finalize の後は変えない）
        void SetName(std::string n) { name = std::move(n); }
        // この種類だけの設定値（AI-6）。名前・子・Decorator・Service は、全部のノードに共通なので保存する側が扱う
        virtual void VisitProperties(BTPropertyVisitor& v) { (void)v; }

        // 木を作るときに付け足す（Finalize の後は変えない）。続けて書けるように自分を返す
        BTNode& AddDecorator(std::unique_ptr<BTDecorator> decorator);
        BTNode& AddService(std::unique_ptr<BTService> service);
        template <class T, class... A> BTNode& Decorate(A&&... args) { return AddDecorator(std::make_unique<T>(std::forward<A>(args)...)); }
        template <class T, class... A> BTNode& Serve(A&&... args) { return AddService(std::make_unique<T>(std::forward<A>(args)...)); }

        int DecoratorCount() const { return static_cast<int>(decorators.size()); }
        const BTDecorator& DecoratorAt(int i) const { return *decorators[i]; }
        int ServiceCount() const { return static_cast<int>(services.size()); }
        const BTService& ServiceAt(int i) const { return *services[i]; }
        int ChildCount() const { return static_cast<int>(children.size()); }
        const BTNode& ChildAt(int i) const { return *children[i]; }

        int Index() const { return index; }             // 木の中の番号（根から順＝前順。Finalize で決まる）
        int Depth() const { return depth; }             // 根が 0

        // エディタ上の箱の位置（AI-7b。グラフ上の左上。ファイルの版 2 から保存する。動かすときには使わない）
        bool  HasEditorPos() const { return hasEditorPos; }
        float EditorX() const { return editorX; }
        float EditorY() const { return editorY; }
        void  SetEditorPos(float x, float y) { editorX = x; editorY = y; hasEditorPos = true; }
        // 子を、エディタ上の左右の位置（x）の順に並べ替える（UE と同じく、左の子から実行する）。並びが変わったら true。
        // 呼んだ後は BehaviorTree::Finalize をし直す（番号が変わる）
        bool  SortChildrenByEditorX();

        // ---- エディタだけが使う：Decorator・Service を直す・消す・並べ替える（AI-7b-2。直した後は Finalize をし直す）----
        BTNode& EditChildAt(int i) { return *children[i]; }
        BTDecorator& EditDecoratorAt(int i) { return *decorators[i]; }
        BTService& EditServiceAt(int i) { return *services[i]; }
        bool RemoveDecorator(int i);
        bool RemoveService(int i);
        bool MoveDecorator(int from, int to);       // Decorator は上から順に調べる（全部通れば入る）
        bool MoveService(int from, int to);         // Service は上から順に動く（順番に意味がある。AI 仲間は 起こす相手 → 狙う敵 → 回復の相手）

    protected:
        // ノードの memory（AI ごとの値）。使うノードは MemorySize と InitMemory を書く
        virtual std::uint32_t MemorySize() const { return 0; }
        virtual void InitMemory(std::uint8_t* mem) const { (void)mem; }

        // 入った瞬間（最初の OnTick の直前）に1回
        virtual void OnEnter(BTContext& ctx, std::uint8_t* mem) const { (void)ctx; (void)mem; }
        // 動いている間、毎フレーム。Running を返すと次のフレームも呼ばれる
        virtual BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const = 0;
        // 動いている途中で止められたとき（Decorator の Abort、上の Composite が別の子へ移った、Stop）。後片付けを書く
        virtual void OnAbort(BTContext& ctx, std::uint8_t* mem) const { (void)ctx; (void)mem; }

        // 木の形が正しいか（Finalize が呼ぶ）。子の数が決まっているノード（SimpleParallel）などが書く
        virtual bool Validate(std::string& error) const { (void)error; return true; }

        // 子を足す・外す（Composite だけが使う）
        BTNode& AddChildNode(std::unique_ptr<BTNode> child);
        std::unique_ptr<BTNode> RemoveChildNode(int i);

        template <class T> static T& Mem(std::uint8_t* mem) { return *std::launder(reinterpret_cast<T*>(mem)); }

    private:
        friend class BehaviorTree;
        friend class BTInstance;
        std::string name;
        std::vector<std::unique_ptr<BTDecorator>> decorators;
        std::vector<std::unique_ptr<BTService>>   services;
        std::vector<std::unique_ptr<BTNode>>      children;
        int           index = -1;
        int           depth = 0;
        std::uint32_t memOffset = 0;
        float         editorX = 0.0f, editorY = 0.0f;
        bool          hasEditorPos = false;
    };

    // 子を持つノードの親（UE の UBTCompositeNode）。Add<T>(...) で子を作って足し、その子を返す（続けて木を組める）
    class BTComposite : public BTNode {
    public:
        using BTNode::BTNode;
        template <class T, class... A> T& Add(A&&... args)
        {
            auto node = std::make_unique<T>(std::forward<A>(args)...);
            T& ref = *node;
            AddChildNode(std::move(node));
            return ref;
        }
        // 作ってあるノードを子にする（読み込み・エディタ用。AI-6）
        BTNode& AddChild(std::unique_ptr<BTNode> child) { return AddChildNode(std::move(child)); }
        // i 番目の子を外して返す（エディタで消すとき。AI-7b-2。外した後は Finalize をし直す）
        std::unique_ptr<BTNode> DetachChild(int i) { return RemoveChildNode(i); }
    };

    // 実際の行動（UE の UBTTaskNode）。子は持たない。OnEnter（UE の ExecuteTask）・OnTick（TickTask）・OnAbort（AbortTask）を書く
    class BTTask : public BTNode {
    public:
        using BTNode::BTNode;
    };

    // ---- 木のアセット（UE の UBehaviorTree ＋ 使う Blackboard のキーの一覧＝UBlackboardData）----
    // 作り方：BehaviorTree tree("名前") → BlackboardTemplate() にキーを登録 → SetRoot<T>(...) で根を作って子を足す → Finalize()
    // ファイル（Data/AI/<名前>.bt.json）からも作れる（AI-6。Serialization/BehaviorTreeSerializer）
    class BehaviorTree {
    public:
        explicit BehaviorTree(std::string name = {}) : name(std::move(name)) {}
        BehaviorTree(const BehaviorTree&) = delete;
        BehaviorTree& operator=(const BehaviorTree&) = delete;

        const std::string& Name() const { return name; }
        void SetName(std::string n) { name = std::move(n); }

        // 読み込んだファイルのパス（AI-7a。LoadBehaviorTree が入れる。C++ で組んだ木は空）。エディタが「動いている木はどのファイルか」を出す
        const std::string& SourcePath() const { return sourcePath; }
        void SetSourcePath(std::string p) { sourcePath = std::move(p); }

        // 作ってあるノードを根にする（読み込み・エディタ用。AI-6）
        void SetRootNode(std::unique_ptr<BTNode> node) { root = std::move(node); finalized = false; }

        // この木が使う Blackboard のキーの一覧（UE の BlackboardData アセット）。AI ごとの Blackboard は、これをコピーして作る。
        // だからどの AI でもキーの番号が同じになり、Decorator・Service・Task は、作るときに引いた番号（BlackboardKey）をそのまま使える
        Blackboard& BlackboardTemplate() { return blackboardTemplate; }
        const Blackboard& BlackboardTemplate() const { return blackboardTemplate; }

        template <class T, class... A> T& SetRoot(A&&... args)
        {
            auto node = std::make_unique<T>(std::forward<A>(args)...);
            T& ref = *node;
            root = std::move(node);
            finalized = false;
            return ref;
        }

        // 番号と memory の場所を決める。木を組み終わったら1回呼ぶ。根が無ければ false（error に理由）
        bool Finalize(std::string* error = nullptr);
        bool IsFinalized() const { return finalized; }

        const BTNode* Root() const { return root.get(); }
        BTNode* EditRoot() { return root.get(); }      // エディタだけが使う（AI-7b-2）
        int NodeCount() const { return static_cast<int>(nodes.size()); }
        const BTNode& NodeAt(int i) const { return *nodes[i]; }          // 前順（表示はこの順に並べると木の形になる）
        // エディタだけが使う：直すためのノード（AI-7b。直した後は Finalize をし直す）。動いている木（const）には使えない
        BTNode& EditNodeAt(int i) { return const_cast<BTNode&>(*nodes[i]); }
        int ServiceCount() const { return static_cast<int>(services.size()); }
        const BTService& ServiceAt(int i) const { return *services[i]; }
        std::uint32_t MemorySize() const { return memorySize; }

    private:
        void Visit(BTNode& node, int depth);

        std::string                   name;
        std::string                   sourcePath;
        Blackboard                    blackboardTemplate;
        std::unique_ptr<BTNode>       root;
        std::vector<const BTNode*>    nodes;        // 前順
        std::vector<const BTService*> services;
        std::uint32_t                 memorySize = 0;
        bool                          finalized = false;
    };

    // ---- 動いている状態（UE の UBehaviorTreeComponent）。AI ごとに1つ ----
    // コピーできる（World::Clone のため）。木は共用、memory と表示用の値はコピーされる
    class BTInstance {
    public:
        // 木をセットする（memory を作り直す。前に動いていた分は止めずに捨てるので、動かす前に1回だけ呼ぶ）
        void SetTree(std::shared_ptr<const BehaviorTree> tree);
        bool HasTree() const { return tree != nullptr; }
        const BehaviorTree* Tree() const { return tree.get(); }

        // 1フレーム動かす。game はテストでゲーム無しに回せるように、dt は別に受け取る
        BTStatus Tick(GameContext& game, Blackboard& blackboard, float dt);
        // 動いている枝を全部止める（UE の StopLogic）。次の Tick で根からやり直す（RestartLogic）
        void Stop(GameContext& game, Blackboard& blackboard);
        bool IsRunning() const;

        // Service が次に動くまでの時間を決め直す（AI-3。UE5 の UBTAuxiliaryNode::ScheduleNextTick に当たる）。
        //   ・Service の TickService の中で呼ぶ：次の間隔を変える（AI ごとの設定値で間隔を決めたいとき）
        //   ・Task などから 0 で呼ぶ：「次のフレームにすぐ動いて」と頼む（狙っていた敵が倒れた、など）
        // 付いたノードが動いていないときは、入ったときに動くので何もしなくてよい
        void ScheduleServiceTick(int serviceIndex, float seconds);

        // 表示用（AI Debugger）
        bool IsNodeActive(int nodeIndex) const { return nodeIndex >= 0 && nodeIndex < static_cast<int>(nodes.size()) && nodes[nodeIndex].active; }
        BTNodeResult LastResult(int nodeIndex) const { return (nodeIndex >= 0 && nodeIndex < static_cast<int>(nodes.size())) ? nodes[nodeIndex].last : BTNodeResult::None; }
        float ServiceTimeLeft(int serviceIndex) const { return (serviceIndex >= 0 && serviceIndex < static_cast<int>(serviceTimers.size())) ? serviceTimers[serviceIndex] : 0.0f; }
        std::uint32_t TickCount() const { return tickCount; }
        // ノードの memory を読むだけ（AI-9b。UE の BT デバッガがノードの memory を読んで値を出すのと同じ）
        const std::uint8_t* NodeMemoryForDebug(const BTNode& node) const { return memory.empty() ? nullptr : memory.data() + node.memOffset; }
    private:
        friend struct BTContext;
        BTStatus RunNode(const BTNode& node, BTContext& ctx);
        void     AbortNode(const BTNode& node, BTContext& ctx);
        bool     DecoratorsPass(const BTNode& node, const BTContext& ctx) const;
        void     TickServices(const BTNode& node, BTContext& ctx, bool entering);
        void     CeaseServices(const BTNode& node, BTContext& ctx);
        std::uint8_t* NodeMemory(const BTNode& node) { return memory.empty() ? nullptr : memory.data() + node.memOffset; }
        std::uint8_t* ServiceMemory(const BTService& s) { return memory.empty() ? nullptr : memory.data() + s.memOffset; }

        struct NodeState {
            bool         active = false;
            BTNodeResult last = BTNodeResult::None;
        };
        std::shared_ptr<const BehaviorTree> tree;
        std::vector<std::uint8_t> memory;           // ノードと Service の memory（場所は木が決める）
        std::vector<NodeState>    nodes;            // ノードごと（番号で引く）
        std::vector<float>        serviceTimers;    // Service ごとの、次に動くまでの残り時間
        std::uint32_t             tickCount = 0;
    };

} // namespace uel
