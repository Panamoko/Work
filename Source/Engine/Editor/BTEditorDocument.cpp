#include "Engine/Editor/BTEditorDocument.h"
#include "Engine/AI/BehaviorTree.h"
#include "Engine/Serialization/BehaviorTreeSerializer.h"

namespace uel {

    bool BTEditorDocument::Open(const std::string& p, std::string* error)
    {
        std::shared_ptr<BehaviorTree> t = LoadBehaviorTree(p, error);
        if (!t) return false;
        path = p;
        undoStack.clear();
        redoStack.clear();
        changing = false;
        Replace(std::move(t));
        MarkSaved();
        return true;
    }

    bool BTEditorDocument::Save(std::string* error)
    {
        if (!tree) { if (error) *error = "nothing is open"; return false; }
        if (!SaveBehaviorTree(*tree, path, error)) return false;
        MarkSaved();
        return true;
    }

    void BTEditorDocument::MarkSaved()
    {
        savedJson = tree ? BehaviorTreeToJson(*tree) : std::string();
        dirty = false;
    }

    void BTEditorDocument::BeginChange()
    {
        if (!tree || changing) return;
        changing = true;
        undoStack.push_back(BehaviorTreeToJson(*tree));
        if (undoStack.size() > kMaxHistory) undoStack.erase(undoStack.begin());
    }

    bool BTEditorDocument::EndChange(std::string* error)
    {
        if (!tree || !changing) return false;
        changing = false;
        std::string why;
        if (!tree->Finalize(&why)) {
            // 形が壊れた（SimpleParallel の子の数など）：直す前の形に戻す
            if (error) *error = why;
            std::shared_ptr<BehaviorTree> back = BehaviorTreeFromJson(undoStack.back(), nullptr);
            undoStack.pop_back();
            if (back) { back->SetSourcePath(path); Replace(std::move(back)); }
            return false;
        }
        redoStack.clear();          // 新しく直したら、やり直しの履歴は消える
        ++revision;
        UpdateDirty();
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
        if (!tree || undoStack.empty()) return false;
        std::shared_ptr<BehaviorTree> back = BehaviorTreeFromJson(undoStack.back(), nullptr);
        if (!back) return false;
        redoStack.push_back(BehaviorTreeToJson(*tree));
        undoStack.pop_back();
        back->SetSourcePath(path);
        Replace(std::move(back));
        UpdateDirty();
        return true;
    }

    bool BTEditorDocument::Redo()
    {
        if (!tree || redoStack.empty()) return false;
        std::shared_ptr<BehaviorTree> next = BehaviorTreeFromJson(redoStack.back(), nullptr);
        if (!next) return false;
        undoStack.push_back(BehaviorTreeToJson(*tree));
        redoStack.pop_back();
        next->SetSourcePath(path);
        Replace(std::move(next));
        UpdateDirty();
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

} // namespace uel
