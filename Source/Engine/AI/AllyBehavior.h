#pragma once
#include "Engine/AI/BehaviorTree.h"
#include <memory>
#include <string>

namespace uel {
    class BTNodeRegistry;

    // AI 仲間（AllyComponent）の Behavior Tree（AI-2〜。CLAUDE.md 12章「AI 仲間の判断を BT に移す計画」）。
    //
    // 木はファイル Data/AI/Ally.bt.json から読む（AI-6。Serialization/BehaviorTreeSerializer）。作るのは最初に呼ばれたとき1回だけで、
    // AI 仲間の全員が同じ木を使う。ファイルが無い・読めないときは、理由を VS の「出力」に [BT] で出し、C++ で組んだ既定の木
    // （BuildDefaultAllyTree。ファイルの元になった木と同じ）を使う。
    //
    // 今の木（AI-5。AI-1 までの Update の判断を全部、木に移し終えた形。動きは今までと同じ）：
    //   Root (SimpleParallel)
    //     [S] FindReviveTarget  …… 起こしに行く相手を選んで予約 → Blackboard の ReviveTarget（AI/AllyServices）
    //     [S] FindTarget        …… 狙う敵を選ぶ → TargetActor
    //     [S] FindHealTarget    …… 回復する相手を選ぶ → HealTarget（Support のときだけ）
    //   ├ メイン：Move (Selector)
    //   │   ├ GoRevive (Task)   [D] ReviveTarget が入っている（止め方 Both）…… 起こす相手へ駆け寄る（AI/AllyTasks）
    //   │   └ Follow (Task)     …… プレイヤーについて行く
    //   └ 後ろ：Hands (Selector)
    //         [S] WeaponUpkeep  …… 毎フレーム：撃つまでの時間・武器の時間・タクティカルリロード（AI/AllyHandTasks）
    //       ├ Heal (Task)       [D] HealTarget が入っている   …… 回復の線をつなぐ
    //       ├ Revive (Task)     [D] ReviveTarget が入っている …… 着いて止まっていれば起こす
    //       └ Shoot (Task)      [D] TargetActor が入っている  …… 撃てる時間になったら、見えるかを調べて撃つ
    //     （Heal と Revive の順番は 2026-12-01 にユーザーが Heal を先に決めた。起こす相手がいる間は FindHealTarget が
    //       HealTarget を空にするので、ふつうは Revive が動く）
    // 動きながら撃つ（起こしに駆け寄る間も撃つ）ので、動く枝と手の枝を SimpleParallel で並べる（12章の計画の形から変えた）。
    // 木の外（AllyComponent）に残るのは、木より先の確かめ（戦闘不能・追う相手・相手がまだ使えるか）と、HUD・アニメの値。
    //
    // Blackboard のキー（UE の BlackboardData）も、この木と一緒に決める（キーの名前は AllyComponent::kBB...）
    constexpr const char* kAllyBehaviorTreeName = "Ally";          // ファイル Data/AI/Ally.bt.json

    // AI 仲間の木を返す（AI-7c から、AI ごとに木のファイルを選べる。AllyComponent の behaviorTree / roleTrees）。
    // nameOrPath は名前（"Ally"）か Data/AI/... のパス。空なら既定の "Ally"。
    // 木はパスごとに1つだけ読み、その木を使う AI 全員で共用する（UE でアセットを1回だけ読むのと同じ）。
    // ファイルが変わっていれば（保存した時刻が違えば）読み直すので、エディタで保存した木は次の Play から使われる。
    // 調べるのは AI が木を受け取るとき（Play の始めに1人1回）だけ。読めない・AI 仲間に使えない木なら、理由を VS の「出力」に
    // [BT] で出して、C++ の既定の木を使う
    std::shared_ptr<const BehaviorTree> GetAllyBehaviorTree(const std::string& nameOrPath = kAllyBehaviorTreeName);

    // AI 仲間の Task・Service を使っている木か（種類の名前が "Ally" で始まる物。エディタが CheckAllyTree をかけるかを決める。AI-7c）
    bool UsesAllyNodes(const BehaviorTree& tree);

    // AI 仲間の Task・Service を、種類の名前から作れる表に登録する（AI-6。読み込みとエディタの前に1回。2回呼んでもよい）
    void RegisterAllyBTNodes(BTNodeRegistry& registry);

    // C++ で組んだ既定の木（Finalize 済み）。ファイルが読めないときの代わりと、ファイルを作り直すときの元
    std::shared_ptr<BehaviorTree> BuildDefaultAllyTree();

    // AI 仲間に使える木か（AllyComponent が使う Blackboard のキー5つが、正しい型であるか）。違えば false と理由
    bool CheckAllyTree(const BehaviorTree& tree, std::string* error = nullptr);

} // namespace uel
