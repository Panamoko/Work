#pragma once
#include "Engine/AI/BehaviorTree.h"
#include <memory>

namespace uel {

    // AI 仲間（AllyComponent）の Behavior Tree（AI-2〜。CLAUDE.md 12章「AI 仲間の判断を BT に移す計画」）。
    // エディタができる（AI-7）までは、木を C++ で組む。作るのは最初に呼ばれたとき1回だけで、AI 仲間の全員が同じ木を使う。
    //
    // 今の木（AI-3。Strangler Fig の2歩目。動きは今までと同じ）：
    //   Root (Selector)
    //     [S] FindReviveTarget  …… 起こしに行く相手を選んで予約 → Blackboard の ReviveTarget（AI/AllyServices）
    //     [S] FindTarget        …… 狙う敵を選ぶ → TargetActor
    //     [S] FindHealTarget    …… 回復する相手を選ぶ → HealTarget（Support のときだけ）
    //   └ LegacyUpdate (Task)   …… 残りの AllyComponent の判断（相手がまだ使えるかの確かめ・動く・撃つ・回復・起こす）。いつも Running
    // AI-4 で「動く」、AI-5 で「撃つ・回復・起こす」を Task に取り出し、LegacyUpdate は消える。
    //
    // Blackboard のキー（UE の BlackboardData）も、この木と一緒に決める（キーの名前は AllyComponent::kBB...）
    std::shared_ptr<const BehaviorTree> GetAllyBehaviorTree();

    // Root の Service の番号（付けた順）。Task が「次のフレームにすぐ選び直して」と頼むときに使う
    // （BTInstance::ScheduleServiceTick(番号, 0)）。木を作るときに、付けた順と合っているかを確かめる
    enum class AllyServiceSlot : int { FindReviveTarget = 0, FindTarget = 1, FindHealTarget = 2 };

} // namespace uel
