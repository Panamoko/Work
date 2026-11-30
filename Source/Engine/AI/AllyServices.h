#pragma once
#include "Engine/AI/BehaviorTree.h"

namespace uel {

    // AI 仲間の Service（AI-3。UE の BTService）。AI 仲間の木（AI/AllyBehavior）の Root に付き、searchInterval（既定 0.3 秒）ごとに
    // 「誰を相手にするか」を選んで Blackboard に書く。AI-2 までの AllyComponent::Update の 1a・1b・1c の「選ぶ」部分を、中身を変えずに移した。
    //
    // 役割の分け方（UE と同じ）：
    //   ・Service：間隔をあけて、周りを調べて相手を選ぶ（重い：全部の Entity を回す・レイを飛ばす）。結果は Blackboard へ。
    //   ・Task（今は LegacyUpdate）：Blackboard の相手を使って動く・撃つ・回復する。相手がまだ使えるかは毎フレーム確かめ（軽い）、
    //     使えなくなったら Blackboard から消して、ScheduleServiceTick(…, 0) で「次のフレームにすぐ選び直して」と頼む。
    //
    // 間隔は AI ごとの設定（AllyComponent::searchInterval。Inspector で変えられる）を使う：TickService の中で ScheduleServiceTick で
    // 次の間隔を入れ直す（UE5 の ScheduleNextTick と同じ）。木に書いた interval は既定の値。
    //
    // 移す途中の割り切り：選んだときの「動き」の後片付け（起こしに行くなら経路を作り直す、新しい敵には構える時間、など）は
    // AllyComponent の中の値を直接変える（friend）。AI-4・AI-5 で、移動と攻撃が Task になったら、その Task の memory に移す。

    // 起こしに行く相手を選ぶ（4-3 の「探す」）。ダウンした味方を見つけたら予約（ReserveRevive）して Blackboard の ReviveTarget へ。
    // 今の相手をまだ続けられるなら何もしない（予約の更新は Task が毎フレーム行う）
    class BTService_AllyFindReviveTarget : public BTService {
    public:
        BTService_AllyFindReviveTarget(std::string name, float interval, BlackboardKey reviveKey)
            : BTService(std::move(name), interval), reviveKey(reviveKey) {
        }
        const char* TypeName() const override { return "AllyFindReviveTarget"; }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey reviveKey;
    };

    // 狙う敵を選ぶ（2-2a の「選ぶ」）。射程の中のいちばん近い敵で、今の敵より 1m 以上近く、見える敵に乗り換える。
    // 見えなかった敵は 1 秒候補から外す。結果は Blackboard の TargetActor へ
    class BTService_AllyFindTarget : public BTService {
    public:
        BTService_AllyFindTarget(std::string name, float interval, BlackboardKey targetKey)
            : BTService(std::move(name), interval), targetKey(targetKey) {
        }
        const char* TypeName() const override { return "AllyFindTarget"; }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey targetKey;
    };

    // 回復する相手を選ぶ（2-3a の「選ぶ」。SupportComponent があるときだけ）。HP の割合が 65% 以下でいちばん低い味方（自分も含む）。
    // 起こしに行く相手がいる間は選ばない（蘇生が先）。結果は Blackboard の HealTarget へ
    class BTService_AllyFindHealTarget : public BTService {
    public:
        BTService_AllyFindHealTarget(std::string name, float interval, BlackboardKey healKey, BlackboardKey reviveKey)
            : BTService(std::move(name), interval), healKey(healKey), reviveKey(reviveKey) {
        }
        const char* TypeName() const override { return "AllyFindHealTarget"; }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey healKey;
        BlackboardKey reviveKey;
    };

} // namespace uel
