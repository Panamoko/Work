#pragma once
#include <memory>
#include <string>

namespace uel {
    class BehaviorTree;

    // Behavior Tree のファイル（AI-6）。置き場所は Data/AI/<名前>.bt.json。
    //
    // 形（JSON）：
    //   {
    //     "version": 1,
    //     "name": "Ally",
    //     "blackboard": [ { "name": "Leader", "type": "Entity" }, ... ],      ← 木が使うキーの一覧（UE の BlackboardData）
    //     "root": {                                                            ← ノード（入れ子）
    //       "type": "SimpleParallel", "name": "Root",
    //       "props": { "finishMode": "Immediate" },                            ← その種類の設定値（VisitProperties の一覧）
    //       "decorators": [ { "type": "Blackboard", "name": "...", "abort": "Both", "inverse": false, "props": { ... } } ],
    //       "services":   [ { "type": "AllyFindTarget", "name": "...", "interval": 0.3, "props": { ... } } ],
    //       "children":   [ { ... }, { ... } ]
    //     }
    //   }
    // ・種類は名前（TypeName()）で書き、読むときは BTNodeRegistry で作る。列挙は名前、Blackboard のキーはキーの名前で書く
    //   （並び順や番号が変わっても、古いファイルが読める）。
    // ・設定値がファイルに無ければ、その種類の初めの値のまま（あとから設定値を足しても、古いファイルが読める）。
    //   ファイルにあっても今のノードに無い設定値は、読まずに捨てる。
    // ・版（version）は、形そのものを変えたときに上げる（AnimGraphSerializer と同じく「その版にある物だけ読む」）。
    //
    // cereal ではなく rapidjson（cereal に入っているもの）を直接使う：ノードの種類ごとに設定値の名前が違うので、
    // 決まった形の構造体（cereal の DTO）より、JSON のオブジェクトをそのまま読み書きするほうが素直なため。

    // 保存する（フォルダが無ければ作る）。失敗したら false と理由
    bool SaveBehaviorTree(const BehaviorTree& tree, const std::string& path, std::string* error = nullptr);
    // JSON の文字列にする（保存と同じ中身。テスト・エディタの元に戻す用）
    std::string BehaviorTreeToJson(const BehaviorTree& tree);

    // 読み込む。読み込んだ木は Finalize 済み（すぐ BTInstance::SetTree に渡せる）。
    // 読めなければ nullptr と理由（どこの何がおかしいか。例："root/children[1]/services[0] (AllyFindTarget): unknown blackboard key 'Foo'"）。
    // 調べること：JSON の形、版、知らない種類、種類違い（Decorator をノードの所に書いた など）、知らないキー・キーの型違い、
    //             設定値の型違い、知らない列挙の名前、子を持てないノードの子、子の数（Finalize の Validate）
    //
    // allowIncomplete（AI-7b-2。BT エディタだけが true にする）：作りかけの木も読む。
    //   ・根が無い（"root": null）・子の数が合わない（Finalize の Validate）・キーが無い／空／型違い（キーは空のまま）でも木を返し、
    //     error にその理由（無ければ空）。木は Finalize に失敗していることがある（IsFinalized が false。番号は付いているので描ける）。
    //   ・JSON の形・版・知らない種類などは、今までどおり nullptr。
    //   ゲームは false のまま（作りかけの木では動かない）。
    std::shared_ptr<BehaviorTree> LoadBehaviorTree(const std::string& path, std::string* error = nullptr, bool allowIncomplete = false);
    std::shared_ptr<BehaviorTree> BehaviorTreeFromJson(const std::string& json, std::string* error = nullptr, bool allowIncomplete = false);

    // 名前だけ（"Ally"）を渡すと、決まった置き場所のパス（"Data/AI/Ally.bt.json"）にして返す。すでにパスの形ならそのまま
    std::string BehaviorTreePathFromName(const std::string& nameOrPath);

} // namespace uel
