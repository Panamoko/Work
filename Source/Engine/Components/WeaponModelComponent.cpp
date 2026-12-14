#include "Engine/Components/WeaponModelComponent.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/PlayerComponent.h"
#include "Engine/Components/AllyComponent.h"
#include "Engine/Components/RoleComponent.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Scene/World.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace uel {

    namespace {
        constexpr float kHealHold = 0.3f;           // 回復が途切れてから、元の武器に持ち替えるまで（秒）
        constexpr float kSwapTime = 0.10f;          // 持ち替えで、下げるのにかかる時間・上げるのにかかる時間（それぞれ。秒）
        constexpr float kRecoilReturn = 14.0f;      // 反動が戻る速さ（大きいほど速い）
        constexpr float kLowerDown = 0.22f;         // 下げきったときに下がる量（m）
        constexpr float kLowerPitch = 35.0f;        // 下げきったときの傾き（度）

        // 今の値 a を目標 b へ、1 秒あたり speed ずつ近づける（UE の FInterpConstantTo）
        float MoveTowards(float a, float b, float step) { return (a < b) ? (std::min)(b, a + step) : (std::max)(b, a - step); }
    }

    void WeaponModelComponent::Update(GameContext& ctx)
    {
        Entity& self = ctx.self;
        const float dt = ctx.dt;

        // 1) 回復しているか（プレイヤーでも AI 仲間でも同じ。誰が操作しているかは、付いている Component で分かる）
        bool healing = false;
        if (auto* pc = self.GetComponent<PlayerComponent>()) healing = pc->IsHealing();
        else if (auto* al = self.GetComponent<AllyComponent>()) healing = al->IsHealing();
        healHold = healing ? kHealHold : (std::max)(0.0f, healHold - dt);
        const bool wantHeal = !healMeshPath.empty() && healHold > 0.0f;

        // 2) 撃ったか・リロード中か：武器の状態（ロールの Component）を見るだけにする。
        //    弾の残りが前のフレームより減っていれば「撃った」。撃つ側（Player / Ally）は、見た目のことを知らなくてよい
        bool reloading = false;
        if (auto* role = self.GetComponent<RoleComponent>()) {
            const int ammo = role->weaponState.ammo;
            if (lastAmmo > 0 && ammo < lastAmmo) recoil = 1.0f;
            lastAmmo = ammo;
            reloading = role->weaponState.IsReloading();
        }
        recoil *= std::exp(-kRecoilReturn * dt);        // 指数で戻す（はじめ速く、だんだんゆっくり）。dt が変わっても同じ速さで戻る

        // 3) 持ち替え：いったん下げて、下げきった所で武器を取り替え、上げる。リロード中は下げたままにする
        const bool swapping = (wantHeal != showHeal);
        lowered = MoveTowards(lowered, (swapping || reloading) ? 1.0f : 0.0f, dt / kSwapTime);
        if (swapping && lowered >= 1.0f) showHeal = wantHeal;

        // 4) 歩きの揺れ：前のフレームからの水平の移動量で、歩く速さを求める（動かした側に聞かなくて済む）
        if (auto* t = self.GetComponent<TransformComponent>()) {
            float speed = 0.0f;
            if (hasLastPos && dt > 1e-5f) {
                const float dx = t->position.x - lastPos.x, dz = t->position.z - lastPos.z;
                speed = std::sqrt(dx * dx + dz * dz) / dt;
                if (speed > 20.0f) speed = 0.0f;        // ワープ（置き直し）は歩きではない
            }
            lastPos = t->position; hasLastPos = true;
            walkAmount = MoveTowards(walkAmount, (std::min)(1.0f, speed / 4.0f), dt * 6.0f);
            walkPhase = std::fmod(walkPhase + speed * 2.2f * dt, XM_2PI);
        }

        // 5) まとめて、位置のずれと傾きにする
        const float lower = lowered * lowered * (3.0f - 2.0f * lowered);    // 動き始めと終わりをなめらかに（SmoothStep）
        animPos.x = std::sin(walkPhase) * fpSway * walkAmount;
        animPos.y = -std::fabs(std::cos(walkPhase)) * fpSway * walkAmount - lower * kLowerDown;   // 1歩ごとに沈む
        animPos.z = -recoil * fpRecoilBack;
        animPitch = lower * kLowerPitch - recoil * fpRecoilUp;
    }

} // namespace uel
