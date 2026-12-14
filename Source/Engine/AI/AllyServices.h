#pragma once
#include "Engine/AI/BehaviorTree.h"

namespace uel {

    // AI 仲間の Service（AI-3。UE の BTService）。AI 仲間の木（AI/AllyBehavior）の Root に付き、searchInterval（既定 0.3 秒）ごとに
    // 「誰を相手にするか」を選んで Blackboard に書く。AI-2 までの AllyComponent::Update の 1a・1b・1c の「選ぶ」部分を、中身を変えずに移した。
    //
    // 役割の分け方（UE と同じ）：
    //   ・Service：間隔をあけて、周りを調べて相手を選ぶ（重い：全部の Entity を回す・レイを飛ばす）。結果は Blackboard へ。
    //   ・Task（AI/AllyTasks・AI/AllyHandTasks）：Blackboard の相手を使って動く・起こす・回復する・撃つ。
    //   ・木の外（AllyComponent::RefreshBlackboard。木より先）：相手がまだ使えるかを毎フレーム確かめ（軽い）、使えなくなったら
    //     Blackboard から消して、ScheduleServiceTick(…, 0) で「すぐ選び直して」と頼む（木より先なので、同じフレームのうちに選び直す。AI-4）。
    //
    // 間隔は AI ごとの設定（AllyComponent::searchInterval。Inspector で変えられる）を使う：TickService の中で ScheduleServiceTick で
    // 次の間隔を入れ直す（UE5 の ScheduleNextTick と同じ）。木に書いた interval は既定の値。
    //
    // 移す途中の割り切り：選んだときの後片付け（起こしに行くなら経路を作り直す、新しい敵には構える時間、など）は
    // AllyComponent の中の値を直接変える（friend）。経路は動く側（AllyComponent）が持つまま。構える時間（attackTimer）も、撃つ Task・回復の Task と同じく AllyComponent に置いている（Task の memory は枝に入るたびに初めに戻るため）。

    // 起こしに行く相手を選ぶ（4-3 の「探す」）。ダウンした味方を見つけたら予約（ReserveRevive）して Blackboard の ReviveTarget へ。
    // 今の相手をまだ続けられるなら何もしない（予約の更新は Task が毎フレーム行う）
    class BTService_AllyFindReviveTarget : public BTService {
    public:
        explicit BTService_AllyFindReviveTarget(std::string name = {}, float interval = 0.3f, BlackboardKey reviveKey = {})
            : BTService(std::move(name), interval), reviveKey(reviveKey) {
        }
        static constexpr const char* kType = "AllyFindReviveTarget";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("reviveKey", reviveKey, BTKeyType(BlackboardKeyType::Entity)); }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey reviveKey;
    };

    // 狙う敵を選ぶ（2-2a の「選ぶ」）。射程の中のいちばん近い敵で、今の敵より 1m 以上近く、見える敵に乗り換える。
    // 見えなかった敵は 1 秒候補から外す。結果は Blackboard の TargetActor へ
    class BTService_AllyFindTarget : public BTService {
    public:
        explicit BTService_AllyFindTarget(std::string name = {}, float interval = 0.3f, BlackboardKey targetKey = {})
            : BTService(std::move(name), interval), targetKey(targetKey) {
        }
        static constexpr const char* kType = "AllyFindTarget";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("targetKey", targetKey, BTKeyType(BlackboardKeyType::Entity)); }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey targetKey;
    };

    // 回復する相手を選ぶ（2-3a の「選ぶ」。SupportComponent があるときだけ）。HP の割合が 65% 以下でいちばん低い味方（自分も含む）。
    // 起こしに行く相手がいる間は選ばない（蘇生が先）。結果は Blackboard の HealTarget へ
    class BTService_AllyFindHealTarget : public BTService {
    public:
        explicit BTService_AllyFindHealTarget(std::string name = {}, float interval = 0.3f, BlackboardKey healKey = {}, BlackboardKey reviveKey = {})
            : BTService(std::move(name), interval), healKey(healKey), reviveKey(reviveKey) {
        }
        static constexpr const char* kType = "AllyFindHealTarget";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override
        {
            v.Key("healKey", healKey, BTKeyType(BlackboardKeyType::Entity));
            v.Key("reviveKey", reviveKey, BTKeyType(BlackboardKeyType::Entity));
            v.Bool("whileReviving", whileReviving);
        }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey healKey;          // 回復したい相手（候補）。本当に回復するかは Hands の点数が決める（AI-9c）
        BlackboardKey reviveKey;
        bool          whileReviving = false;    // true：起こす相手がいる間も、回復したい相手を選ぶ（どちらをするかは点数で決める。AI-9c）
    };


} // namespace uel
