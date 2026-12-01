#pragma once
#include <memory>
#include <string>
#include <vector>

namespace uel {
    class BehaviorTree;

    // Behavior Tree のエディタで開いている「ファイル1つ」（AI-7b。UE のアセットエディタが持つアセットと、取り消しの仕組み
    // ＝Transaction に当たる）。画面（Editor/BehaviorTreeEditor）とは分けて、ImGui を使わない
    // （画面を作り直しても使い回せる。ゲームの外でもテストできる）。
    //
    // 直し方の決まり（UE の FScopedTransaction と同じ考え方）：
    //   doc.BeginChange();        // 直す前に呼ぶ：今の形を「元に戻す」の履歴に積む
    //   ...Tree() を直す...        // 位置を変える・子を並べ替える・設定を変える など
    //   doc.EndChange(&error);    // 直した後に呼ぶ：Finalize し直す（番号が変わる）。形が壊れていたら直す前に戻して false
    // ドラッグのように続く変更は、動かし始めに BeginChange を1回、離したときに EndChange を1回呼ぶ（取り消しも1回で戻る）。
    //
    // 履歴は木の JSON の写し（Serialization/BehaviorTreeSerializer。保存と同じ形）。木は小さい（数 KB）ので、写しで十分軽い。
    // 元に戻す・やり直すと木は作り直される（前の木を指していたポインタは使えなくなる。Revision が変わる）。
    class BTEditorDocument {
    public:
        // 開く（読めたら履歴を空にする）。読めなければ今の木はそのままで false と理由
        bool Open(const std::string& path, std::string* error);
        // 今のパスに保存する
        bool Save(std::string* error);

        BehaviorTree* Tree() const { return tree.get(); }
        const std::string& Path() const { return path; }
        bool IsOpen() const { return tree != nullptr; }
        // 保存してから変わったか（保存したときの JSON と比べる。元に戻して同じ形になれば「変わっていない」）
        bool IsDirty() const { return dirty; }

        void BeginChange();
        bool EndChange(std::string* error = nullptr);
        // BeginChange の後、何も直さなかったことにする（積んだ履歴を捨てる）
        void CancelChange();

        bool CanUndo() const { return !undoStack.empty(); }
        bool CanRedo() const { return !redoStack.empty(); }
        bool Undo();
        bool Redo();

        // 木の形・中身が変わるたびに +1（画面が並べ直す・選び直す合図）
        int Revision() const { return revision; }
        // 「今の形を保存したときの形」とみなす（開いたときに、位置の無い箱へ自動の位置を入れた後など。変更ありにしないため）
        void MarkSaved();

        static constexpr size_t kMaxHistory = 100;     // 元に戻せる回数

    private:
        void Replace(std::shared_ptr<BehaviorTree> t);
        void UpdateDirty();

        std::shared_ptr<BehaviorTree> tree;
        std::string path;
        std::string savedJson;              // 保存した（開いた）ときの形
        std::vector<std::string> undoStack, redoStack;
        bool changing = false;              // BeginChange 〜 EndChange の間
        bool dirty = false;
        int  revision = 0;
    };

} // namespace uel
