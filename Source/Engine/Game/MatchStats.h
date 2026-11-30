#pragma once
#include "Engine/Game/Role.h"

namespace uel {

    // 1人分の成績（5-5b。Result の画面の表に出す）
    struct MemberStats {
        int   kills = 0;        // とどめを刺した敵の数（HP が 0 をまたいだ瞬間の弾を撃った人）
        float damage = 0.0f;    // 敵に与えたダメージ（残りの HP までしか数えない。撃ちすぎた分は入らない）
        float healing = 0.0f;   // 回復した HP（満タンを超えた分は入らない。Support が自分を回復した分も入る）
    };

    // チーム（3人）の成績（5-5b）。UE の PlayerState が持つ試合の成績（キル数・スコアなど）に当たる。
    // 3人はロールが1つずつ違うので、ロールの番号で引く（決まった大きさの配列なので、数えるときにメモリを確保しない）。
    // GameFlow が持つ（Stage から Result へ Scene が変わっても残る）。Stage の始めに PartySetup が Reset する。
    struct MatchStats {
        MemberStats members[kRoleCount];    // Role の順（Tank / DPS / Support）
        bool        active = false;         // このステージで数えたか（PartySetup のある Stage だけ。false なら表を出さない）

        void Reset() { *this = MatchStats{}; active = true; }
        MemberStats& ForRole(Role r) { return members[(int)r]; }
        const MemberStats& ForRole(Role r) const { return members[(int)r]; }
    };

} // namespace uel
