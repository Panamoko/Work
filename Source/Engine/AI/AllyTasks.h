#pragma once
#include "Engine/AI/BehaviorTree.h"

namespace uel {

    // AI 仲間の動く Task（AI-4。UE の BTTask）。AI 仲間の木（AI/AllyBehavior）の SimpleParallel のメイン（Move）で使う。
    // 手の枝の Task は AI/AllyHandTasks（AI-5）。
    //
    // どちらも「どこへ・どこまで近づくか・止まったらどちらを向くか」だけを決めて、
    // 経路に沿って動く処理（AllyComponent::MoveAlongPath。UE の PathFollowingComponent）を呼ぶ。経路（std::vector）は
    // ノードの memory に置けない（ただの値ではない）ので、UE と同じく、動く側（AllyComponent）が持つ。
    // 地面と重力も MoveAlongPath の最後でかかる（AI-5。1フレームに1回）。
    // どちらも終わらない（Running のまま）。止める・切り替えるのは木（Decorator と Selector）の仕事。
    // 戦闘不能の間は、木ごと止まる（AI-5。AllyComponent::Update）。

    // 起こしに行く（4-3 の「駆け寄る」）。Blackboard の ReviveTarget へ kReviveReach（1.2m）まで近づき、止まったら相手を向く。
    // 木では「ReviveTarget が入っている」Decorator（止め方 Both）の下に置く：相手が決まったらついて行くのをやめてこちらへ、
    // 相手がいなくなったらついて行くへ戻る。予約の更新とあきらめる判断は、木より先（AllyComponent::RefreshBlackboard）で行う
    class BTTask_AllyMoveToRevive : public BTTask {
    public:
        explicit BTTask_AllyMoveToRevive(std::string name = {}, BlackboardKey reviveKey = {}) : BTTask(std::move(name)), reviveKey(reviveKey) {}
        static constexpr const char* kType = "AllyMoveToRevive";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("reviveKey", reviveKey, BTKeyType(BlackboardKeyType::Entity)); }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey reviveKey;
    };

    // ついて行く（1-1）。Blackboard の Leader（プレイヤー）へ followDistance まで近づき、resumeDistance より離れたら動き出す。
    // 止まっている間は、回復している味方 → 狙っている敵 → プレイヤー、の順に、いる相手のほうを向く
    class BTTask_AllyFollow : public BTTask {
    public:
        explicit BTTask_AllyFollow(std::string name = {}, BlackboardKey leaderKey = {}, BlackboardKey targetKey = {}, BlackboardKey healKey = {})
            : BTTask(std::move(name)), leaderKey(leaderKey), targetKey(targetKey), healKey(healKey) {
        }
        static constexpr const char* kType = "AllyFollow";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("leaderKey", leaderKey, BTKeyType(BlackboardKeyType::Entity)); v.Key("targetKey", targetKey, BTKeyType(BlackboardKeyType::Entity)); v.Key("healKey", healKey, BTKeyType(BlackboardKeyType::Entity)); }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey leaderKey;
        BlackboardKey targetKey;
        BlackboardKey healKey;
    };

} // namespace uel
