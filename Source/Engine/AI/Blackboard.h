#pragma once
#include "Engine/Scene/EntityId.h"
#include <DirectXMath.h>
#include <cstdint>
#include <string>
#include <vector>

namespace uel {

    // Blackboard（AI-1。UE の BlackboardComponent に当たる）。
    // AI が判断に使う情報を「名前（キー）→ 値」で持つ入れ物。Behavior Tree の Service が書き、Decorator と Task が読む
    // （AI-2 から）。AI-1 では、AllyComponent が今の判断の結果をここにも書き、表示（AIDebugOverlay）で確かめる。
    //
    // 作りの決まり：
    //   ・キーは最初に AddKey で登録し、戻ってきた BlackboardKey（番号）で読み書きする。毎フレーム名前の文字列で探さない。
    //   ・型は登録したときに決まる。違う型で読み書きしたら何もしない（Debug ではアサートで知らせる）。
    //   ・Entity は EntityId で持つ（ポインタは持たない）。相手が消えると generation が合わなくなり、World::Get が nullptr を返す。
    //     だから World::Clone（Play 開始）でそのまま複製しても壊れない。
    //   ・値が本当に変わったときだけ、キーごとの「変わった回数」を 1 増やす（AI-2 で、Decorator が「条件が変わったか」を
    //     安く調べるのに使う。UE の Blackboard の値が変わったときの通知の代わり）。
    // 今は、キーの一覧（UE の BlackboardData アセット）を使う側（AllyComponent）がコードで登録する。AI-6 でアセットにする。
    enum class BlackboardKeyType : std::uint8_t { Bool, Int, Float, Vector, Entity };   // 並び順を変えない（AI-6 で保存に使う）

    const char* BlackboardKeyTypeName(BlackboardKeyType type);

    // キーの番号。無効（-1）のキーで読み書きしても何も起きない
    struct BlackboardKey {
        int index = -1;
        bool IsValid() const { return index >= 0; }
    };

    class Blackboard {
    public:
        // キーを登録する。同じ名前がもうあれば、そのキーを返す（型が違えば無効なキー）
        BlackboardKey AddKey(const char* name, BlackboardKeyType type);
        // 名前でキーを探す（無ければ無効）。最初に1回だけ使い、結果を覚えておく
        BlackboardKey FindKey(const char* name) const;

        int KeyCount() const { return static_cast<int>(entries.size()); }
        const std::string& KeyName(int index) const { return entries[index].name; }
        BlackboardKeyType KeyType(int index) const { return entries[index].type; }

        // 値を書く（型が違う・キーが無効なら何もしない）。値が変わったときだけ「変わった回数」が増える
        void SetBool(BlackboardKey key, bool value);
        void SetInt(BlackboardKey key, int value);
        void SetFloat(BlackboardKey key, float value);
        void SetVector(BlackboardKey key, const DirectX::XMFLOAT3& value);
        void SetEntity(BlackboardKey key, EntityId value);     // 無効な EntityId = 「相手がいない」

        // 値を読む（型が違う・キーが無効なら初期値：false / 0 / (0,0,0) / 無効な EntityId）
        bool GetBool(BlackboardKey key) const;
        int GetInt(BlackboardKey key) const;
        float GetFloat(BlackboardKey key) const;
        DirectX::XMFLOAT3 GetVector(BlackboardKey key) const;
        EntityId GetEntity(BlackboardKey key) const;

        // そのキーの値が変わった回数（キーが無効なら 0）。前に覚えた回数と違えば、その間に値が変わった
        std::uint32_t GetChangeCount(BlackboardKey key) const;

        // 番号で読む（表示用。キーの一覧を順に回すとき）
        BlackboardKey KeyAt(int index) const { return BlackboardKey{ (index >= 0 && index < KeyCount()) ? index : -1 }; }

        // ---- キーの一覧を直す（AI-7b-2。BT エディタが木のキーの一覧＝BlackboardTemplate を直すときだけ使う。動いている AI には使わない）----
        // 名前を変える（空・ほかのキーと同じ名前なら false）。番号は変わらないので、キーを使っているノードはそのまま
        bool RenameKey(int index, const std::string& name);
        // 型を変える（値は初めに戻す）
        void SetKeyType(int index, BlackboardKeyType type);
        // 消す。後ろのキーの番号が 1 つずつ前にずれる（使っている側の番号は呼んだ側が直す）
        void RemoveKey(int index);

    private:
        // 値は型ごとの欄に入れる（共用体にしない。EntityId・XMFLOAT3 を安全にコピーできるように。1つ 40 バイトほど）
        struct Entry {
            std::string       name;
            BlackboardKeyType type = BlackboardKeyType::Bool;
            bool              b = false;
            int               i = 0;
            float             f = 0.0f;
            DirectX::XMFLOAT3 v{ 0.0f, 0.0f, 0.0f };
            EntityId          e;
            std::uint32_t     changes = 0;
        };
        std::vector<Entry> entries;

        Entry* Writable(BlackboardKey key, BlackboardKeyType type);
        const Entry* Readable(BlackboardKey key, BlackboardKeyType type) const;
    };

} // namespace uel
