#pragma once
#include "Engine/AI/BehaviorTree.h"

namespace uel {

    // AI 仲間の「手」の枝の Task と Service（AI-5。UE の BTTask / BTService）。AI 仲間の木（AI/AllyBehavior）の
    // SimpleParallel の後ろの枝（Hands）で使う。動く枝（AI/AllyTasks）の後に動くので、動いた後の位置から撃つ・回復する。
    //
    //   Hands (Selector)   [S] WeaponUpkeep（毎フレーム：撃つまでの時間・武器の時間・タクティカルリロード）
    //     ├ Revive  [D] ReviveTarget が入っている …… 着いて止まっていれば起こす（4-3）
    //     ├ Heal    [D] HealTarget が入っている   …… 回復の線をつなぐ（2-3。Support のときだけ）
    //     └ Shoot   [D] TargetActor が入っている  …… 撃てる時間になったら、見えるかを調べて撃つ（2-2・3-5）
    //
    // 3つの Task は、1フレームの仕事をして、すぐ終わる（Success / Failure）。だから Hands は毎フレーム前の子から選び直す：
    // 起こしていれば回復も撃ちもしない、回復していれば撃たない（AI-2 までの「起こす → 回復 → 撃つ」の if / else と同じ優先度）。
    // 続ける Task（Running）にしないのは、「起こす相手はいるが、まだ着いていない」間に撃つため（Revive が Failure → 下の子へ）。
    // UE の Decorator は条件が変わったときだけ選び直すので、毎フレーム選び直したいこの枝は、Task をすぐ終わらせる形にした。

    // 起こす：起こす相手に kReviveRange（2m）まで近づいて止まっていれば、起こす（続けている間、毎フレーム進める。攻撃されても続ける）。
    // 着いていなければ Failure（＝駆け寄りながら撃つ）
    class BTTask_AllyRevive : public BTTask {
    public:
        explicit BTTask_AllyRevive(std::string name = {}, BlackboardKey reviveKey = {}) : BTTask(std::move(name)), reviveKey(reviveKey) {}
        static constexpr const char* kType = "AllyRevive";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("reviveKey", reviveKey, BTKeyType(BlackboardKeyType::Entity)); }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey reviveKey;
    };

    // 回復：回復の線でつないでいる間、毎秒 healPerSecond ずつ回復する（満タンを超えない。チームの成績に回復量を足す）
    class BTTask_AllyHeal : public BTTask {
    public:
        explicit BTTask_AllyHeal(std::string name = {}, BlackboardKey healKey = {}) : BTTask(std::move(name)), healKey(healKey) {}
        static constexpr const char* kType = "AllyHeal";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("healKey", healKey, BTKeyType(BlackboardKeyType::Entity)); }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey healKey;
    };

    // 撃つ：撃てる時間（AI の撃つ間隔の下限・構える時間）と武器（リロード中でない・間隔・弾）がそろったら、もう一度見えるかを調べて撃つ。
    // 見えなければ撃たず、その敵をしばらく候補から外して、すぐ選び直してもらう（壁の向こうの敵にこだわらない）
    class BTTask_AllyShoot : public BTTask {
    public:
        explicit BTTask_AllyShoot(std::string name = {}, BlackboardKey targetKey = {}) : BTTask(std::move(name)), targetKey(targetKey) {}
        static constexpr const char* kType = "AllyShoot";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Key("targetKey", targetKey, BTKeyType(BlackboardKeyType::Entity)); }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey targetKey;
    };

    // リロードを始める（AI-9c）。「いつ詰め替えるか」は Task では決めず、付ける点数（UtilityScore）が決める。
// 始めたフレームだけ Success。リロード中・満タンなら Failure（＝次の子へ。詰め替えている間も、回復・起こすはできる）。
// リロードの時間は WeaponUpkeep が毎フレーム進める
    class BTTask_AllyReload : public BTTask {
    public:
        explicit BTTask_AllyReload(std::string name = {}) : BTTask(std::move(name)) {}
        static constexpr const char* kType = "AllyReload";
        const char* TypeName() const override { return kType; }
    protected:
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
    };

    // 毎フレームの手の準備（間隔 0 ＝毎フレーム）：撃つまでの時間を減らす、武器の時間を進める（リロード・連射の間隔）、
    // 敵のいない時間を数える、タクティカルリロード（敵のいない状態が 1 秒続き、弾が 1/4 以下なら詰め替える）。
    // 回復・撃つより先に動く（Service は付いたノードの子より先に動く）。AI-2 までの Update の 5) の最初の部分と同じ。
    //
    // writeKeys をオンにすると、点数の材料（弾の割合・狙う敵までの距離）を Blackboard に書く（AI-9c）。
    // 子の点数より先に動くので、UtilityScore はこのフレームの値を読める。既定はオフ（今までの木は何も変わらない）
    class BTService_AllyWeaponUpkeep : public BTService {
    public:
        // 狙う敵がいないときに書く距離（m）。「とても遠い」と同じに扱う
        static constexpr float kNoEnemyDistance = 99.0f;

        explicit BTService_AllyWeaponUpkeep(std::string name = {}, BlackboardKey targetKey = {}) : BTService(std::move(name), 0.0f), targetKey(targetKey) {}
        static constexpr const char* kType = "AllyWeaponUpkeep";
        const char* TypeName() const override { return kType; }
        void VisitProperties(BTPropertyVisitor& v) override
        {
            v.Key("targetKey", targetKey, BTKeyType(BlackboardKeyType::Entity));
            v.Bool("tacticalReload", tacticalReload);
            // キー2つは、書くときだけ見せる（UtilityScore の key と同じ形。オフの木にキーが無くても、読み込みのエラーにならない）
            v.Bool("writeKeys", writeKeys);
            if (writeKeys) {
                v.Key("ammoKey", ammoKey, BTKeyType(BlackboardKeyType::Float));
                v.Key("enemyDistanceKey", enemyDistanceKey, BTKeyType(BlackboardKeyType::Float));
            }
            else {
                ammoKey = enemyDistanceKey = BlackboardKey{};      // 見えない所に古い番号を残さない（キーを消すと番号がずれるため）
            }
        }
        void TickService(BTContext& ctx, std::uint8_t* mem) const override;
    private:
        BlackboardKey targetKey;
        bool          tacticalReload = true;    // 敵のいない間の自動の詰め替え。点数で決める木（AllyReload を入れた木）ではオフにする
        bool          writeKeys = false;
        BlackboardKey ammoKey;                  // Float：弾の残り ÷ 装弾数（0 から 1）
        BlackboardKey enemyDistanceKey;         // Float：狙う敵までの距離（m）。いなければ kNoEnemyDistance
    };



} // namespace uel
