#pragma once
#include "Engine/AI/Blackboard.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace uel {
    class BehaviorTree;
    class BTNode;

    // Behavior Tree のエディタで開いている「ファイル1つ」（AI-7b。UE のアセットエディタが持つアセットと、取り消しの仕組み
    // ＝Transaction に当たる）。画面（Editor/BehaviorTreeEditor）とは分けて、ImGui を使わない
    // （画面を作り直しても使い回せる。ゲームの外でもテストできる）。
    //
    // 直し方の決まり（UE の FScopedTransaction と同じ考え方）：
    //   doc.BeginChange();        // 直す前に呼ぶ：今の形を「元に戻す」の履歴に積む
    //   ...Tree() を直す...        // 位置を変える・子を並べ替える・設定を変える など
    //   doc.EndChange(&error);    // 直した後に呼ぶ：Finalize し直す（番号が変わる）
    // ドラッグのように続く変更は、動かし始めに BeginChange を1回、離したときに EndChange を1回呼ぶ（取り消しも1回で戻る）。
    // ノード・Decorator・Service・キーを足す／消す操作（AI-7b-2）は、中で BeginChange / EndChange をする関数を使う。
    //
    // 作りかけの木（AI-7b-2）：エディタでは、根が無い・子の数が足りない（SimpleParallel）・キーが空、の木も持てる
    // （組み立てている途中を許す）。そういう木は保存しない（Save が断る）。正しいかは IsValid / Problem で分かる。
    // 調べ方は「保存する形にして、ゲームと同じ読み方（BehaviorTreeFromJson）で読めるか」なので、ゲームが読める木だけが保存できる。
    //
    // 履歴は木の JSON の写し（Serialization/BehaviorTreeSerializer。保存と同じ形）。木は小さい（数 KB）ので、写しで十分軽い。
    // 元に戻す・やり直すと木は作り直される（前の木を指していたポインタは使えなくなる。Revision が変わる）。
    class BTEditorDocument {
    public:
        // 開く（読めたら履歴を空にする。作りかけの木も開ける）。読めなければ今の木はそのままで false と理由
        bool Open(const std::string& path, std::string* error);
        // 今のパスに保存する（形が正しくなければ保存しないで false と理由）
        bool Save(std::string* error);
        // 別のパスに保存し、以後はそのファイルを開いているものとする（AI-7c。木の名前もファイルの名前にする。履歴はそのまま）
        bool SaveAs(const std::string& newPath, const std::string& treeName, std::string* error);

        BehaviorTree* Tree() const { return tree.get(); }
        const std::string& Path() const { return path; }
        bool IsOpen() const { return tree != nullptr; }
        // 保存してから変わったか（保存したときの JSON と比べる。元に戻して同じ形になれば「変わっていない」）
        bool IsDirty() const { return dirty; }

        // 形が正しいか（ゲームがこのまま読めるか）。正しくなければ Problem に理由（どこの何か）
        bool IsValid() const { return problem.empty(); }
        const std::string& Problem() const { return problem; }
        // ゲームの側の確かめを足す（例：AI 仲間の木なら、AllyComponent が使うキーがあるか＝CheckAllyTree）。開く前に入れる
        using ExtraCheck = std::function<bool(const BehaviorTree&, std::string*)>;
        void SetExtraCheck(ExtraCheck check) { extraCheck = std::move(check); }

        void BeginChange();
        bool EndChange(std::string* error = nullptr);
        // BeginChange の後、何も直さなかったことにする（積んだ履歴を捨てる）
        void CancelChange();
        bool IsChanging() const { return changing; }

        bool CanUndo() const { return !undoStack.empty(); }
        bool CanRedo() const { return !redoStack.empty(); }
        bool Undo();
        bool Redo();

        // 木の形・中身が変わるたびに +1（画面が並べ直す・選び直す合図）
        int Revision() const { return revision; }
        // 「今の形を保存したときの形」とみなす（開いたときに、位置の無い箱へ自動の位置を入れた後など。変更ありにしないため）
        void MarkSaved();

        // ---- ノードを直す（AI-7b-2）。番号は Tree()->NodeAt の番号。できなければ何も変えずに false / nullptr と理由 ----
        // 子を足す（親は子を持てるノード）。parentIndex が -1 なら根を作る（根が無いときだけ）。x, y はエディタ上の位置。
        // 足した後、兄弟を左右の位置の順に並べる。戻り値は足したノード（次に木が作り直されるまで使える）
        BTNode* AddNode(int parentIndex, const std::string& type, float x, float y, std::string* error);
        // 消す（子も一緒に）。根を消すと木は空になる（右クリックで根を作り直せる）
        bool DeleteNode(int nodeIndex, std::string* error);
        // Decorator・Service を足す（いちばん下に）。キーの設定には、使える型の最初のキーを入れておく
        bool AddDecorator(int nodeIndex, const std::string& type, std::string* error);
        bool AddService(int nodeIndex, const std::string& type, std::string* error);
        bool RemoveDecorator(int nodeIndex, int i);
        bool RemoveService(int nodeIndex, int i);
        bool MoveDecorator(int nodeIndex, int from, int to);
        bool MoveService(int nodeIndex, int from, int to);

        // ---- Blackboard のキー（AI-7b-2。木の BlackboardTemplate）----
        bool AddKey(const std::string& name, BlackboardKeyType type, std::string* error);
        bool RenameKey(int index, const std::string& name, std::string* error);
        // 型を変える。そのキーを使っている設定が、新しい型を受け付けなければ断る
        bool SetKeyType(int index, BlackboardKeyType type, std::string* error);
        // 消す。使っている所があれば断る（どこで使っているかを error に）
        bool RemoveKey(int index, std::string* error);
        // そのキーを使っている所（"Shoot / [D] TargetActor is set : key" の形。表示用）
        std::vector<std::string> KeyUsers(int index) const;
        // まだ無い名前（base、base2、base3 …）
        std::string UniqueKeyName(const std::string& base) const;

        static constexpr size_t kMaxHistory = 100;     // 元に戻せる回数

    private:
        void Replace(std::shared_ptr<BehaviorTree> t);
        void UpdateDirty();
        void UpdateProblem();
        void PushUndo();

        std::shared_ptr<BehaviorTree> tree;
        std::string path;
        std::string savedJson;              // 保存した（開いた）ときの形
        std::vector<std::string> undoStack, redoStack;
        std::string problem;                // 空なら正しい形
        ExtraCheck extraCheck;
        bool changing = false;              // BeginChange 〜 EndChange の間
        bool dirty = false;
        int  revision = 0;
    };

} // namespace uel
