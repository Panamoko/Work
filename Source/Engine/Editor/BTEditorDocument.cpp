#include "Engine/Editor/BTEditorDocument.h"
#include "Engine/AI/BehaviorTree.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/Serialization/BehaviorTreeSerializer.h"

namespace uel {

    namespace {
        // ---- 木の中の Blackboard のキーの設定を全部たどる（キーを消す・型を変えるときの確かめ・番号の付け替え）----
        // fn(場所の文字, キー, 使える型)
        using KeyFn = std::function<void(const std::string&, BlackboardKey&, unsigned)>;

        class KeyVisitor : public BTPropertyVisitor {
        public:
            KeyVisitor(const KeyFn& fn, std::string where) : fn(fn), where(std::move(where)) {}
            void Float(const char*, float&) override {}
            void Int(const char*, int&) override {}
            void Bool(const char*, bool&) override {}
            void Enum(const char*, int&, const char* const*, int) override {}
            void Key(const char* name, BlackboardKey& key, unsigned allowedTypes) override { fn(where + " : " + name, key, allowedTypes); }
        private:
            const KeyFn& fn;
            std::string where;
        };

        std::string Title(const std::string& name, const char* type) { return name.empty() ? std::string(type) : name; }

        void ForEachKey(BTNode& n, const KeyFn& fn)
        {
            const std::string title = Title(n.Name(), n.TypeName());
            { KeyVisitor v(fn, title); n.VisitProperties(v); }
            for (int i = 0; i < n.DecoratorCount(); ++i) {
                BTDecorator& d = n.EditDecoratorAt(i);
                KeyVisitor v(fn, title + " / [D] " + Title(d.Name(), d.TypeName()));
                d.VisitProperties(v);
            }
            for (int i = 0; i < n.ServiceCount(); ++i) {
                BTService& s = n.EditServiceAt(i);
                KeyVisitor v(fn, title + " / [S] " + Title(s.Name(), s.TypeName()));
                s.VisitProperties(v);
            }
            for (int i = 0; i < n.ChildCount(); ++i) ForEachKey(n.EditChildAt(i), fn);
        }

        // 足したばかりの物の空のキーに、使える型の最初のキーを入れる（UE も、Blackboard のキーの設定は使える最初のキーで始まる）
        template <class T> void AssignDefaultKeys(T& element, const Blackboard& bb)
        {
            KeyFn fn = [&bb](const std::string&, BlackboardKey& key, unsigned allowed) {
                if (key.IsValid()) return;
                for (int i = 0; i < bb.KeyCount(); ++i)
                    if (allowed == 0 || (allowed & (1u << static_cast<unsigned>(bb.KeyType(i))))) { key = BlackboardKey{ i }; return; }
                };
            KeyVisitor v(fn, std::string());
            element.VisitProperties(v);
        }

        // node の親と、親の中の何番目か（根なら nullptr）
        BTNode* FindParent(BTNode& from, const BTNode* target, int& childIndex)
        {
            for (int i = 0; i < from.ChildCount(); ++i) {
                if (&from.ChildAt(i) == target) { childIndex = i; return &from; }
                if (BTNode* p = FindParent(from.EditChildAt(i), target, childIndex)) return p;
            }
            return nullptr;
        }

        bool SetError(std::string* error, const std::string& what)
        {
            if (error) *error = what;
            return false;
        }
    }

    bool BTEditorDocument::Open(const std::string& p, std::string* error)
    {
        std::string why;
        std::shared_ptr<BehaviorTree> t = LoadBehaviorTree(p, &why, true);      // 作りかけの木も開く
        if (!t) return SetError(error, why);
        path = p;
        undoStack.clear();
        redoStack.clear();
        changing = false;
        Replace(std::move(t));
        MarkSaved();
        UpdateProblem();
        if (error) error->clear();
        return true;
    }

    bool BTEditorDocument::Save(std::string* error)
    {
        if (!tree) return SetError(error, "nothing is open");
        if (!IsValid()) return SetError(error, problem);     // ゲームが読めない木は保存しない
        if (!SaveBehaviorTree(*tree, path, error)) return false;
        MarkSaved();
        return true;
    }

    bool BTEditorDocument::SaveAs(const std::string& newPath, const std::string& treeName, std::string* error)
    {
        if (!tree) return SetError(error, "nothing is open");
        if (!IsValid()) return SetError(error, problem);
        if (changing) return SetError(error, "a change is in progress");
        const std::string oldName = tree->Name();
        tree->SetName(treeName);
        if (!SaveBehaviorTree(*tree, newPath, error)) { tree->SetName(oldName); return false; }
        path = newPath;
        tree->SetSourcePath(newPath);
        ++revision;
        MarkSaved();
        return true;
    }

    void BTEditorDocument::MarkSaved()
    {
        savedJson = tree ? BehaviorTreeToJson(*tree) : std::string();
        dirty = false;
    }

    void BTEditorDocument::PushUndo()
    {
        undoStack.push_back(BehaviorTreeToJson(*tree));
        if (undoStack.size() > kMaxHistory) undoStack.erase(undoStack.begin());
    }

    void BTEditorDocument::BeginChange()
    {
        if (!tree || changing) return;
        changing = true;
        PushUndo();
    }

    // 番号を付け直し、形を確かめる。作りかけ（子が足りない など）でも変更は残す（直している途中を許す。保存だけ断る）
    bool BTEditorDocument::EndChange(std::string* error)
    {
        if (!tree || !changing) return false;
        changing = false;
        tree->Finalize(nullptr);
        redoStack.clear();          // 新しく直したら、やり直しの履歴は消える
        ++revision;
        UpdateDirty();
        UpdateProblem();
        if (error) error->clear();
        return true;
    }

    void BTEditorDocument::CancelChange()
    {
        if (!changing) return;
        changing = false;
        undoStack.pop_back();
    }

    bool BTEditorDocument::Undo()
    {
        if (!tree || changing || undoStack.empty()) return false;
        std::shared_ptr<BehaviorTree> back = BehaviorTreeFromJson(undoStack.back(), nullptr, true);
        if (!back) return false;
        redoStack.push_back(BehaviorTreeToJson(*tree));
        undoStack.pop_back();
        back->SetSourcePath(path);
        Replace(std::move(back));
        UpdateDirty();
        UpdateProblem();
        return true;
    }

    bool BTEditorDocument::Redo()
    {
        if (!tree || changing || redoStack.empty()) return false;
        std::shared_ptr<BehaviorTree> next = BehaviorTreeFromJson(redoStack.back(), nullptr, true);
        if (!next) return false;
        undoStack.push_back(BehaviorTreeToJson(*tree));
        redoStack.pop_back();
        next->SetSourcePath(path);
        Replace(std::move(next));
        UpdateDirty();
        UpdateProblem();
        return true;
    }

    void BTEditorDocument::Replace(std::shared_ptr<BehaviorTree> t)
    {
        tree = std::move(t);
        ++revision;
    }

    void BTEditorDocument::UpdateDirty()
    {
        dirty = tree && BehaviorTreeToJson(*tree) != savedJson;
    }

    // ゲームと同じ読み方で読めるか（保存する形 → BehaviorTreeFromJson）。直すたびに1回（木は数 KB なので軽い）
    void BTEditorDocument::UpdateProblem()
    {
        problem.clear();
        if (!tree) return;
        std::string why;
        std::shared_ptr<BehaviorTree> check = BehaviorTreeFromJson(BehaviorTreeToJson(*tree), &why);
        if (!check) { problem = why.empty() ? std::string("invalid tree") : why; return; }
        if (extraCheck && !extraCheck(*check, &why)) problem = why.empty() ? std::string("invalid tree") : why;
    }

    // ---- ノード ----
    BTNode* BTEditorDocument::AddNode(int parentIndex, const std::string& type, float x, float y, std::string* error)
    {
        if (!tree) { SetError(error, "nothing is open"); return nullptr; }
        const BTNodeTypeInfo* info = GetBTNodeRegistry().Find(type);
        if (!info || info->kind != BTElementKind::Node) { SetError(error, "unknown node type '" + type + "'"); return nullptr; }
        std::unique_ptr<BTNode> node = info->makeNode();
        node->SetName(type);
        node->SetEditorPos(x, y);
        AssignDefaultKeys(*node, tree->BlackboardTemplate());
        BTNode* added = node.get();

        if (parentIndex < 0) {
            if (tree->Root()) { SetError(error, "the tree already has a root"); return nullptr; }
            BeginChange();
            tree->SetRootNode(std::move(node));
            EndChange();
            return added;
        }
        if (parentIndex >= tree->NodeCount()) { SetError(error, "no such node"); return nullptr; }
        BTComposite* parent = dynamic_cast<BTComposite*>(&tree->EditNodeAt(parentIndex));
        if (!parent) { SetError(error, "this node cannot have children (only Selector / Sequence / SimpleParallel can)"); return nullptr; }
        BeginChange();
        parent->AddChild(std::move(node));
        parent->SortChildrenByEditorX();
        EndChange();
        return added;
    }

    bool BTEditorDocument::DeleteNode(int nodeIndex, std::string* error)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return SetError(error, "no such node");
        BTNode* target = &tree->EditNodeAt(nodeIndex);
        if (target == tree->Root()) {
            BeginChange();
            tree->SetRootNode(nullptr);
            EndChange();
            return true;
        }
        int childIndex = -1;
        BTComposite* parent = dynamic_cast<BTComposite*>(FindParent(*tree->EditRoot(), target, childIndex));
        if (!parent) return SetError(error, "no parent");
        BeginChange();
        parent->DetachChild(childIndex);     // 外した子（とその子たち）はここで消える
        EndChange();
        return true;
    }

    bool BTEditorDocument::AddDecorator(int nodeIndex, const std::string& type, std::string* error)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return SetError(error, "no such node");
        std::unique_ptr<BTDecorator> d = GetBTNodeRegistry().CreateDecorator(type);
        if (!d) return SetError(error, "unknown decorator type '" + type + "'");
        d->SetName(type);
        AssignDefaultKeys(*d, tree->BlackboardTemplate());
        BeginChange();
        tree->EditNodeAt(nodeIndex).AddDecorator(std::move(d));
        EndChange();
        return true;
    }

    bool BTEditorDocument::AddService(int nodeIndex, const std::string& type, std::string* error)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return SetError(error, "no such node");
        std::unique_ptr<BTService> s = GetBTNodeRegistry().CreateService(type);
        if (!s) return SetError(error, "unknown service type '" + type + "'");
        s->SetName(type);
        AssignDefaultKeys(*s, tree->BlackboardTemplate());
        BeginChange();
        tree->EditNodeAt(nodeIndex).AddService(std::move(s));
        EndChange();
        return true;
    }

    // Decorator・Service を消す・並べ替える：できるか先に確かめ、できるときだけ履歴に積む
    bool BTEditorDocument::RemoveDecorator(int nodeIndex, int i)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return false;
        BTNode& n = tree->EditNodeAt(nodeIndex);
        if (i < 0 || i >= n.DecoratorCount()) return false;
        BeginChange();
        n.RemoveDecorator(i);
        return EndChange();
    }

    bool BTEditorDocument::RemoveService(int nodeIndex, int i)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return false;
        BTNode& n = tree->EditNodeAt(nodeIndex);
        if (i < 0 || i >= n.ServiceCount()) return false;
        BeginChange();
        n.RemoveService(i);
        return EndChange();
    }

    bool BTEditorDocument::MoveDecorator(int nodeIndex, int from, int to)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return false;
        BTNode& n = tree->EditNodeAt(nodeIndex);
        if (from < 0 || from >= n.DecoratorCount() || to < 0 || to >= n.DecoratorCount() || from == to) return false;
        BeginChange();
        n.MoveDecorator(from, to);
        return EndChange();
    }

    bool BTEditorDocument::MoveService(int nodeIndex, int from, int to)
    {
        if (!tree || nodeIndex < 0 || nodeIndex >= tree->NodeCount()) return false;
        BTNode& n = tree->EditNodeAt(nodeIndex);
        if (from < 0 || from >= n.ServiceCount() || to < 0 || to >= n.ServiceCount() || from == to) return false;
        BeginChange();
        n.MoveService(from, to);
        return EndChange();
    }

    // ---- Blackboard のキー ----
    std::vector<std::string> BTEditorDocument::KeyUsers(int index) const
    {
        std::vector<std::string> users;
        if (!tree || !tree->EditRoot()) return users;
        KeyFn fn = [&](const std::string& where, BlackboardKey& key, unsigned) { if (key.index == index) users.push_back(where); };
        ForEachKey(*tree->EditRoot(), fn);
        return users;
    }

    std::string BTEditorDocument::UniqueKeyName(const std::string& base) const
    {
        if (!tree) return base;
        const Blackboard& bb = tree->BlackboardTemplate();
        if (!bb.FindKey(base.c_str()).IsValid()) return base;
        for (int n = 2;; ++n) {
            const std::string name = base + std::to_string(n);
            if (!bb.FindKey(name.c_str()).IsValid()) return name;
        }
    }

    bool BTEditorDocument::AddKey(const std::string& name, BlackboardKeyType type, std::string* error)
    {
        if (!tree) return SetError(error, "nothing is open");
        if (name.empty()) return SetError(error, "the key name is empty");
        if (tree->BlackboardTemplate().FindKey(name.c_str()).IsValid()) return SetError(error, "key '" + name + "' already exists");
        BeginChange();
        tree->BlackboardTemplate().AddKey(name.c_str(), type);
        return EndChange();
    }

    bool BTEditorDocument::RenameKey(int index, const std::string& name, std::string* error)
    {
        if (!tree) return SetError(error, "nothing is open");
        Blackboard& bb = tree->BlackboardTemplate();
        if (index < 0 || index >= bb.KeyCount()) return SetError(error, "no such key");
        if (bb.KeyName(index) == name) return true;
        if (name.empty()) return SetError(error, "the key name is empty");
        if (bb.FindKey(name.c_str()).IsValid()) return SetError(error, "key '" + name + "' already exists");
        BeginChange();
        bb.RenameKey(index, name);       // 番号は変わらないので、使っている設定はそのまま新しい名前で保存される
        return EndChange();
    }

    bool BTEditorDocument::SetKeyType(int index, BlackboardKeyType type, std::string* error)
    {
        if (!tree) return SetError(error, "nothing is open");
        Blackboard& bb = tree->BlackboardTemplate();
        if (index < 0 || index >= bb.KeyCount()) return SetError(error, "no such key");
        if (bb.KeyType(index) == type) return true;
        std::string blocked;
        if (tree->EditRoot()) {
            KeyFn fn = [&](const std::string& where, BlackboardKey& key, unsigned allowed) {
                if (key.index == index && allowed != 0 && (allowed & (1u << static_cast<unsigned>(type))) == 0 && blocked.empty())
                    blocked = where;
                };
            ForEachKey(*tree->EditRoot(), fn);
        }
        if (!blocked.empty())
            return SetError(error, "'" + blocked + "' uses this key and cannot take " + BlackboardKeyTypeName(type));
        BeginChange();
        bb.SetKeyType(index, type);
        return EndChange();
    }

    bool BTEditorDocument::RemoveKey(int index, std::string* error)
    {
        if (!tree) return SetError(error, "nothing is open");
        Blackboard& bb = tree->BlackboardTemplate();
        if (index < 0 || index >= bb.KeyCount()) return SetError(error, "no such key");
        const std::vector<std::string> users = KeyUsers(index);
        if (!users.empty()) {
            std::string list;
            for (const std::string& u : users) list += (list.empty() ? "" : ", ") + u;
            return SetError(error, "key '" + bb.KeyName(index) + "' is used by: " + list);
        }
        BeginChange();
        bb.RemoveKey(index);
        // 後ろのキーの番号が 1 つ前にずれるので、設定の番号も付け替える
        if (tree->EditRoot()) {
            KeyFn fn = [index](const std::string&, BlackboardKey& key, unsigned) { if (key.index > index) --key.index; };
            ForEachKey(*tree->EditRoot(), fn);
        }
        return EndChange();
    }

} // namespace uel
