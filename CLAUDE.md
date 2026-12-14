# UE-Like Engine（就職作品）作業ガイド

**協力型 PvE FPS**（Left 4 Dead 2 の協力プレイ ＋ Overwatch のロール制）を、自作の UE ライクなエンジン（C++17 / DirectX11）で作るプロジェクト。2026-11-09 に「Overwatch 風 FPS」から方針を変えた（0章）。
このファイルは、別セッションでも同じ前提で作業するための「ルール」と「現状」のまとめ。
将来、AI の挙動を本格的にするために AI Editor（Behavior Tree・Utility AI・AI Perception・Pathfinding・EQS・AI Debugger）を入れる計画がある（12章。2026-11-13）。

---

## 0. 作っているゲーム（協力型 PvE）

**基準の資料**：`C:\Users\2240192\Desktop\Claude用_協力型PvE_FPS_プロジェクト共有資料.docx`（2026-11-09）。ゲームの仕様・ロードマップ・未決定事項はこの資料に従う。資料の「既存エンジンの現状」は AI 共有用の資料から写したものなので、**実装の前に必ず実際のコードで確かめる**。

### 決まっていること
- **プレイヤー1人＋AI 仲間2人**（オンラインではない）。プレイヤーが **Tank / DPS / Support** から1つ選び、残り2ロールを AI が担当。ステージ中は変えない。
- FPS 視点（TPS は必須にしない）。1ステージは通常約10分、苦戦時15分程度。
- **ウェーブ制**：ウェーブの敵を全滅させると次へ、最後にボス戦。
- **武器**：ロールごとの専用武器。弾は実質無限だが、マガジン単位でリロードする。今のヒットスキャンの射撃を使い回し、武器ごとのダメージ・連射間隔・拡散・装弾数・リロードを足す。
- **アビリティ**：通常アビリティ1つ（クールダウン制）。ULT は通常より少し強い程度で、ダメージ・回復でゲージがたまる案。**先に通常攻撃と通常アビリティでロールの差を作り、ULT は後回しでよい**。
- **ダウン・蘇生**：HP 0 で Downed（移動・攻撃不可）。プレイヤー・AI・AI 同士で蘇生できる。制限時間を過ぎると Dead。3人とも戦えない、またはプレイヤーがダウンしたまま時間切れでゲームオーバー。**蘇生と通常の回復は別の仕組みにする**。
- **回復**は Support のアビリティが基本（マップの回復アイテムは主にしない）。AI の Support は味方の HP や危険度で回復する相手を選ぶ。
- **ボス**：通常・突進・特殊攻撃が目標（最初は少数のパターンでよい）。行動を「予備動作 → 攻撃 → 硬直」に分け、Tank が引き受け・DPS が攻撃・Support が回復、という分担を感じられるようにする。
- **AI 仲間は段階的に**：Phase 1 追従・攻撃・Support の回復 → 2 蘇生・危険回避 → 3 ロール別の連携 → 4 状況判断 → 5 プレイヤーの「集合」指示（将来）。
- **見せ場**は AI 仲間の行動・連携と、ゲームとしての完成度・遊びやすさ。自作エンジンは技術的な強みとして補足する。採用担当向けに 3〜5 分の短いデモ（ロール選択、AI の追従・攻撃・回復・蘇生、ボス戦の連携）を用意する。
- キャラの見た目は未定（人型・ロボット・スタイライズを固定しない）。

### ロードマップ（資料の 9章）
| 段階 | 内容 | 終わりの目安 | 状況 |
|---|---|---|---|
| 0 現状確認 | Player / Opponent / HP / Spawner / GameRule / NavGrid のコードを確認 | 拡張する所と依存関係が分かる | **済み**（2026-11-09。下の「コードを調べて分かったこと」） |
| 1 3人チーム | ロール選択、プレイヤー＋AI 2人、AI の追従 | どのロールでも3人そろう | **済み**（2026-11-13）。1-1 AI 仲間1体の追従 → 1-1b AllyComponent の保存（版 20）→ 1-2 陣営（a 味方撃ちを止める・b 敵が AI 仲間も狙う・c AI 仲間の戦闘不能）→ 1-3 ロール選択画面（版 21）→ 1-4 Stage 開始時に3人を配置（ロールの Component・PartySetup・名札。版 22） |
| 2 基本の AI 戦闘 | AI の攻撃、Support の回復 | 追従・攻撃・回復が動く | **済み**（2026-11-16）。2-1 射撃を共通の処理に（`Game/WeaponTrace`）→ 2-2 AI 仲間の攻撃（a 狙う・撃つ → b 弾の線の表示 → c Inspector と保存。版 23）→ 2-3 Support の回復（a 選んで回復する → b 回復の線の表示） |
| 3 武器 | ロール専用武器、リロード | 3ロールの戦い方が違う | **仕組みは済み**（2026-11-16）。3-1 マウスを固定する視点操作 → 3-2 プレイヤーの Support の回復（右クリック）→ 3-3 武器の仕組み（`Game/Weapon`。連射・装弾数・リロード・HUD の弾数）→ 3-5 AI 仲間も同じ武器で撃つ。**各ロールの武器の種類と値は、キャラのモデルが決まってから**（ユーザーの希望。今は3ロールとも同じ仮の値） |
| 4 ダウン・蘇生 | 相互蘇生、制限時間、復帰時の HP | プレイヤーも AI も蘇生できる | **済み**（2026-11-17）。4-1 ダウンの状態（`LifeStateComponent`・ゲームオーバーの判定）→ 4-2 プレイヤーが E 長押しで起こす → 4-3 AI 仲間が起こしに行く（予約）→ 4-4 見た目（ダウンの印・画面の色・低い視点・アニメのパラメータ） |
| 5 ウェーブ・勝敗 | 全滅で次のウェーブ、ボス、クリア・ゲームオーバー | Title から Result まで一周 | **済み**（2026-11-30。コミット `05c1590`「ゲーム一周完成」）。5-1 道と案内ロボット（**済み** 2026-11-17。版 24）→ 5-2 止まる場所でウェーブを始める（**済み** 2026-11-18。版 25）→ 5-3 仮のボス（**済み** 2026-11-18。版 26）→ 5-4 MP_Island で Stage を作る（a 当たり判定の BVH **済み** 2026-11-20 → b 草・花・海を当たり判定から外す **済み** 2026-11-20。版 27 → c NavGrid を島に合わせる **済み** 2026-11-20。版 28 → d Stage を置く **済み** 2026-11-22）→ 5-5 Result の画面（a 結果の基本 **済み** 2026-11-22 → b チームの成績 **済み** 2026-11-30 → c ボタン 3 つ **済み** 2026-11-30。版 29） |
| 6 アビリティ | 通常アビリティ、クールダウン、ULT | ロールの能力が戦闘に出る | |
| 7 ボス・敵 | 攻撃パターン、敵の種類 | 役割分担でボスを倒せる | |
| 8 UI・演出・調整 | HUD、音、エフェクト、難易度 | 説明なしで遊び方が分かる | |
| 9 AI の高度化 | 蘇生の判断、危険回避、連携、集合 | AI を仲間と感じられる | AI Editor（BT・Utility・Perception・EQS・Debugger）の計画は12章。**段階 5 の後、段階 6 より先に AI のセッションで始める**（2026-11-30 にユーザーが決めた。AI 仲間の判断を BT に移してから、段階 6 のアビリティを使う判断を BT の上で作るため） |

### 決めた設計
- **「誰が操作するか」と「何ができるか（ロール）」を別の Component に分ける**（2026-11-09 決定）。
  - 操作する側：`PlayerComponent`（プレイヤーの入力）、`AllyComponent`（AI 仲間の判断。全ロール共通。追従・狙う敵の選択・蘇生など）
  - ロール：`TankComponent` / `DPSComponent` / `SupportComponent`（そのロールで「できること」＝武器の値・アビリティの動作だけ。「いつ使うか」は操作する側が決める）。作るのは段階 3（武器）と 6（アビリティ）
  - 組み合わせ：プレイヤーの DPS ＝ `PlayerComponent` ＋ `DPSComponent`、AI の Support ＝ `AllyComponent` ＋ `SupportComponent`。3ロール × 2操作を 3＋2 個の部品で作れる。
  - 現場での対応：UE の PlayerController / AIController（同じ Pawn をどちらも操作できる）と、Gameplay Ability System の Ability。
  - AI のロールごとの判断の違い（Tank は前に出る、Support は HP の低い味方を優先、など）は、`AllyComponent` が付いているロールの Component を見て変える（AI の Phase 3「役割連携」。ロードマップでは段階 9）。
- **陣営は「操作する側」から決める**（1-2。`Game/Team.h`。ヘッダだけ）。`GetTeam(e)`：Player・Ally を持てば `Players`、Opponent を持てば `Enemies`、どれも無ければ `None`。`GetAttitude(a, b)`：Friendly / Neutral / Hostile。UE の `FGenericTeamId`・`ETeamAttitude`（陣営は Controller が持つ）に合わせた。Entity ごとに変えたくなったら `TeamComponent` を足し、`GetTeam` がそれを先に見る（呼ぶ側は変わらない）。
  - **味方に当たった弾は、そこで止まる**（ダメージ・ヒットマーカーなし。奥の敵に届かない）。ユーザーが選んだ（2026-11-10）。戦闘不能の味方は弾を止めない。撃つ位置が体の中にある（重なっている）味方も素通り（AI-9d）。
  - HP 0 でその場で消えるのは陣営 `None` の物（的・箱）だけ。敵は自分で倒れてから消え、味方は消えない。
  - **敵の狙い**：HP が残っている敵対陣営の中で、いちばん近い相手。0.5 秒ごとに選び直し（`retargetInterval`）、今の相手より 1m 以上近いときだけ乗り換える（`retargetMargin`）。HPComponent の無い物は狙わない。
  - **AI 仲間の HP 0 は、その場で戦闘不能**（`AllyComponent::IsIncapacitated`）。止まって `Dead` をアニメに渡し、敵に狙われない。HP が戻れば（蘇生）動き出す。段階 4 から、ダウン・Dead の状態と時間は `LifeStateComponent` が持つ（下の「ダウン・蘇生」）。
- **ロール**（1-3。`Game/Role.h`）：`enum class Role { Tank, DPS, Support }`（並び順を変えない）、`RoleName` / `RoleDescription`。選んだロールは `GameFlow::playerRole`（UE の GameInstance に当たる）。Play を始めるたびに既定の **DPS** に戻す（`Engine::StartPlay`）。
  - ロール選択の画面は `ScreenUIComponent` の `roleSelect`（オンでボタン1つの代わりに3つのロール。1 / 2 / 3 キー、Enter は今のロール）。
  - 流れ：Title →(START)→ **RoleSelect** →(ロールを選ぶ)→ Stage →… → Result →(RETRY)→ **RoleSelect**（RETRY でロール選択へ戻る。ユーザーが選んだ）。5-5c から Result のボタンは3つ：「もう一度」→ Stage（同じロールのまま）、「ロール選択」→ RoleSelect、「タイトル」→ Title。
- **3人の配置**（1-4）：ロールの Component は `RoleComponent`（`GetRole()` だけの親）と `TankComponent` / `DPSComponent` / `SupportComponent`。今は中身が無く、保存もしない（Play 開始時に付ける）。`PartySetupComponent`（UE の GameMode に当たる）を Stage の GameRule の Entity に付けておくと、Play の最初のフレームに1回だけ、プレイヤーに選んだロールを付け、残り2ロールの AI 仲間を `allyPrefab`（既定 `Data/Prefabs/Ally.prefab.json`）から作ってプレイヤーの左後ろ・右後ろ（`spawnBack` 2m、`spawnSide` 1.5m）に置き、名前を「Ally (Tank)」のようにする。AI 仲間は Prefab から出す（Scene に置かない）。ユーザーが選んだ。
  - AI 仲間の頭の上に名札（ロールの名前をロールの色で。Tank 青・DPS 橙・Support 緑、戦闘不能は灰色）。ユーザーが選んだ。Prefab が読めないと HUD に `PartySetup: ally prefab not found`。
- **射撃は共通の処理**（2-1。`Game/WeaponTrace.h/.cpp`）：`TraceShot(ctx, 位置, 向き)`（UE の `LineTraceSingleByChannel`。いちばん手前の当たり＝`ShotHit`。撃った本人・倒れている最中の敵・戦闘不能の味方は素通り）と `ApplyShotDamage(ctx, 当たり, ダメージ)`（UE の `ApplyPointDamage`。味方・HP の無い物には入らない。戻り値はダメージが入ったか）。プレイヤーも AI 仲間もこれで撃つ。
- **AI 仲間の攻撃**（2-2a）：0.3 秒ごとに射程（25m）の中のいちばん近い敵を選ぶ（今の敵より 1m 以上近いときだけ乗り換え）。乗り換える前と撃つ直前に `TraceShot` で見えるか（間に壁・味方がいないか）を調べ、見えない敵は 1 秒候補から外す。新しい敵には 0.3 秒構えてから撃つ。追いかけながらでも撃ち、止まっているときは敵を向く。強さはユーザーの答え「プレイヤーより少し弱い」に合わせた。3-5 から武器はロールの武器（下の「武器」）。
- **Support の回復**（2-3a。ユーザーが選んだ 2026-11-13）：Overwatch のイラリーのように「左クリック＝攻撃、右クリック＝回復の線」の2つを持ち、**同時には使わない（回復が先）**。値は `SupportComponent`（`healPerSecond` 12、`healRange` 15m、`healStartRatio` 0.65、`healStopRatio` 1.0。Play の始めに付くので保存しない）、判断は `AllyComponent`。
  - HP の割合が 65% 以下の味方（**自分も含む**。戦闘不能は蘇生で扱うので除く）のうち、いちばん低い相手を 0.3 秒ごとに選び、満タンまで回復。今の相手より 20% 以上低い味方がいれば乗り換え。線が壁でさえぎられたら止める（`IsLineBlocked`。味方の体は線を止めない）。回復をやめてから撃つまで 0.3 秒（持ち替え）。止まっているときは回復の相手を向く。アニメへ `Heal`（Bool）。
  - **プレイヤーが Support のとき**（3-2）：右クリックを押している間、**照準の線上**（`TraceShot`、`healRange` まで）のいちばん手前が HP の残っている味方なら回復する（0.1 秒ごとに調べ直す）。**自分は回復できない**（どちらもユーザーが選んだ）。押している間は撃たない。HUD に回復の線。イラリーの「回復のエネルギー（使うと減り、休むとたまる）」はまだ無い。満タンの味方にも線は出る。
- **視点の操作**（3-1。ユーザーが選んだ）：Viewport をクリックするとマウスを固定（UE の PIE と同じ）。`ClipCursor` で Viewport の中に閉じ込め、毎フレーム `SetCursorPos` で真ん中に戻して、動いた量を視点に使う。カーソルは隠す。Esc・ウィンドウが手前でなくなる・Play を止める、で離す。固定したクリックでは撃たない（離すまで）。右クリックが空いたので回復に使う。マウスの加速（Windows のポインターの精度）がかかったまま（Raw Input ではない）。
- **武器**（3-3・3-5。`Game/Weapon.h/.cpp`）：**値と状態を分ける**。
  - 値 `WeaponStats`（UE の武器の Data Asset）：`damage, pellets`（1回に出る弾の数。ショットガン用）`, fireInterval, spreadDeg, magazineSize, reloadTime, range, automatic`。ロールごとの値は `Weapon.cpp` の表 `kRoleWeapons` の1か所だけ（UE の DataTable の考え方）。`WeaponForRole(role)`。**今は3ロールとも同じ仮の値**（34 ダメージ・0.25 秒の連射・12 発・リロード 1.5 秒・ずれ 0・射程 100m）。種類と値はモデルが決まってから入れる（ユーザーの希望）。
  - 状態 `WeaponState`（弾の残り・次に撃てるまで・リロードの残り・乱数）は `RoleComponent::weaponState`（UE で弾数を武器のインスタンスが持つのと同じ）。ロールが無いときは操作する側が自分の予備を使う。
  - 共通の関数：`UpdateWeapon`（毎フレーム。最初に満タンにする）、`CanFire`、`StartReload`、`FireWeapon`（弾の数だけ `SpreadDirection` → `TraceShot` → `ApplyShotDamage`。撃ち切ったら自動でリロード）、`SpreadDirection`（UE の `VRandCone`）。
  - プレイヤー：左を押している間撃つ（`automatic`）、R でリロード。HUD の右下に「残り / 装弾数」（1/4 以下で橙、0 で赤）、リロード中はバーと `RELOADING`。
  - **AI 仲間**（ユーザーが選んだ「同じ武器＋AI の下限」）：ダメージ・装弾数・リロード・弾の数は武器から。撃つ間隔は武器の間隔と `AllyComponent::attackInterval`（AI の下限 0.8 秒）の遅いほう。ずれは、狙う向きを `aimSpread`（AI の腕前 2 度）でずらしてから武器のずれ。弾が切れたら自動でリロード、**敵のいない状態が 1 秒続き、弾が 1/4 以下なら先に詰め替える**（タクティカルリロード。ユーザーが選んだ）。左下の HP の横に弾数（リロード中は `RELOAD`）。保存の版 23 の `alAtkDamage` は形を変えないために残しているが使っていない。
- **ダウン・蘇生**（段階 4。`Components/LifeStateComponent.h/.cpp`。値はユーザーが選んだ 2026-11-16）：
  - 状態は `Alive → Downed →（30 秒）→ Dead`、Downed から蘇生 3 秒で Alive（HP は最大の **50%**）。Dead は**ステージの終わりまで戻らない**。**蘇生している人が攻撃されても続ける**。値は `downDuration` / `reviveTime` / `reviveHpRatio`。`HPComponent` は敵も使うので変えず、状態は別の部品にした（UE の Lyra の Health Component の死亡状態、GAS の `State.Downed` タグに当たる）。`PartySetup` が Play の始めに3人へ付ける。保存しない。無い Entity は今までどおり。
  - **約束：Alive 以外の間は HP を 0 に保つ。** だから「HP が残っている ＝ Alive」がいつも成り立ち、敵の狙い・Support の回復・AI 仲間の戦闘不能は「HP が残っているか」で見るだけで正しく動く。
  - 蘇生は長押しのインタラクション：起こす側が続けている間、毎フレーム `AddReviveProgress(自分, dt)` を呼ぶ。0.1 秒呼ばれないと進み具合は 0 に戻る。**起こされている間はダウンの制限時間が止まる**（私が決めた。変えるなら `LifeStateComponent.cpp` の1行）。2人で起こしても速くならない。
  - 負け（`GameRuleComponent`）：プレイヤーが Dead、または3人とも戦えない（ダウンか Dead）。プレイヤーがダウンしただけでは終わらない。ダウン・Dead の味方は弾が素通りする。ダウン中のプレイヤーは見回しだけできる。
  - プレイヤー（4-2）：2m 以内でいちばん近いダウンした味方を、**E を押し続けて**起こす（その間は動けない・撃てない・回復できない・リロードできない）。ほかの人が起こしている相手には手を足さない。
  - AI 仲間（4-3。AI の Phase 2）：ダウンした味方（プレイヤーも）がいれば、**追従・回復より先に**駆け寄って起こす（L4D2 のボットと同じ）。向かう前に `ReserveRevive` で**予約**し、予約のある相手はもう1人の AI は選ばない（2人とも行かない。UE の Smart Object の予約・AI の Token の考え方）。予約は毎フレーム更新し、0.5 秒更新が無いと外れる。プレイヤーが先に起こし始めたら AI はあきらめる。走っている間は撃つ、起こしている間は撃たない・回復しない。**危険は避けない**（段階 9）。
  - 見た目（4-4）：プレイヤーのダウン中は画面を暗い赤で覆い、`DOWNED 秒数` と「仲間の助けを待っています」、目の高さを 3 割下げる。起こされている間は照準の下に `REVIVING` のバー。ダウンした仲間には赤く脈打つ丸と「+」、`DOWNED 秒数 距離`（壁越しでも見え、画面の外なら方向の画面の端に出す）。Dead の名札の下に `DEAD`。アニメへ `Downed`（Bool。Dead も同時に true）と `Revive`（Bool）を渡す（グラフにはまだ無い）。
- **ウェーブの進め方**（段階 5。ユーザーが選んだ 2026-11-17。5-1〜5-3 は済み）：**通常 3 ウェーブ＋ボス**。**案内役の小さいロボット**が道を進み、「止まる場所」に着いたらその場所のウェーブが始まる（ウェーブの間の時間は、ステージの大きさ＝ロボットが進む距離で決まる）。
  - ロボットは、ウェーブを倒した後、**プレイヤーが近くでキーを押して合図すると**次へ進む（L4D のセーフルームの扉に近い）。
  - 敵はロボットを**攻撃しない**（案内だけ。守る要素は後で足せる）。
  - 道は Scene に置く**経由点の Entity**（順番と「ここで止まる」）。UE の Target Point / スプラインに当たる。
  - 敵は**止まる場所ごとの Spawner** から出す（ロボットが着いたら、その場所の Spawner だけが始まる。UE でトリガーが Spawner を起動する作り）。
  - ウェーブを倒したときのごほうびは**無し**（回復は Support、起こすのは仲間の仕事のまま）。
  - ボスは段階 7 まで**大きくて硬い敵を仮に置く**（今の敵の Prefab を大きく・HP を多くした Boss の Prefab を最後に1体。画面の上にボスの HP バー）。
  - **5-1 道と案内ロボット**（済み。コミット `bf00516`）：
    - `GuidePointComponent`（ヘッダだけ。`order`・`stopHere`。保存する）を置いた Entity の位置が経由点。`GuideComponent`（`moveSpeed` 2・`signalRange` 4m・`markerHeight` 2.2。保存する）がロボット。
    - ロボットは Play の始めに1回だけ経由点を集めて `order` の順に並べ（同じ番号は置いた順。`stable_sort`）、位置を覚える（経由点は動かない前提）。点から点へ**まっすぐ**進む（壁は避けない。曲がる所に点を置く）。地面の高さは 0.1 秒ごとに調べてなめらかに寄せる。
    - 状態は `Waiting → Moving → Finished`。**Stage の最初も合図を待つ**。プレイヤーが水平 4m 以内で、HP が残っている（ダウン中は不可）ときに **F**（`InputState::signalPressed`。E は起こすに使っているので F にした）で出発。「止まる場所」に着くと Waiting、最後の点に着くと Finished。近くにいる間はプレイヤーを向く。
    - 5-2 のための値：`GetStopsReached()`（着いた止まる場所の数。0 = 出発前）、`GetStopCount()`、`GetState()`、`CanSignal()`、`HasError()`（経由点が無い）。
    - 表示は `Editor/GuideOverlay`（`ViewportPanel.cpp` が 900 行を超えないように分けた）。編集中は経由点を水色の線でつなぎ、番号と「STOP n」。Play 中はロボットの頭の上に水色のひし形（壁越し、画面の外なら端。合図待ちは脈打つ）と「合図待ち／移動中 距離」、4m 以内で「F：ロボットを進める」。経由点が無いと `Guide: no route points`。
    - アニメへ `Speed`（Float）と `Waiting`（Bool）。ロボットのモデルは `Data/Model/Direction Robot/friendly_sci-fi_robot_with_animations.glb`（高さ約 2m。アニメは Free_Fall・Look_Wave・Sitting だけで、歩きが無い）。
    - **ロボットと経由点の Entity は、「+ 作成」で付く MeshRenderer（灰色の立方体）を外す**（残すと壁として弾を止め、地面にもなる）。
    - 制限：ロボットはプレイヤーを待たずに進む、プレイヤーはすり抜ける、ロボットが2体あると同じ道を使い印は1体目だけ。
  - **5-2 止まる場所でウェーブを始める**（済み。コミット `b38dca4`）：
    - `SpawnerComponent::activateAtStop`（保存する。版 25 の `spStop`）：0 = Play の始めから（今までどおり。版 24 以前のファイルもこれ）、1 以上 = ロボットの `GetStopsReached()` がその番号に届いたら始まる（`CheckActivation`）。それまでは眠っている（`IsDormant()`）。**眠っている Spawner は「終わっていない」**ので、GameRule のクリア判定は変えずに使える。止まる場所の Spawner はウェーブ数 1 で使う想定（2 以上ならその場所で小さい波が続く）。
    - Spawner はロボットの ID を覚え、見つからないときだけ 0.5 秒ごとに探す。エラーの文は `ErrorText()`：`Spawner: prefab not found` / `no guide robot` / `stop not on route`（番号が止まる場所の数より大きい）。HUD の上の真ん中に赤で出す。
    - ロボット：止まっている間、今の番号の Spawner が1つでも終わっていなければ `IsFighting()`（0.2 秒ごとに調べる。着いた瞬間にも調べる。眠っている Spawner も「終わっていない」に入るので、更新の順番に左右されない）。その間は F を受け付けない。終わった瞬間に 3 秒「WAVE CLEAR」と「ロボットのところで F を押すと、次へ進みます」（最後の点では出さない）。Spawner の無い止まる場所は、すぐ合図を待つ。
    - 作り：Spawner がロボットを見て始まり、ロボットが Spawner を見て合図を受け付ける（直接見合う形）。部品が増えたら、ウェーブを管理する部品（UE の GameMode / GameState）にまとめる案。
    - HUD：ロボットがいて止まる場所が1つ以上あれば、上の真ん中は `WAVE 着いた止まる場所の数 / 止まる場所の数`（N は Spawner の無い止まる場所も数える）。大きな「WAVE n」は、いちばん新しく始まった Spawner の `activateAtStop`。ロボットの印の下は「戦闘中 / 合図待ち / 移動中 距離」。
    - 制限：止まる場所の番号は「ここで止まる」の点を順に数えたものなので、経由点を足し引きするとずれる。止まる場所に着くまで、そこの敵は出ない。
  - **5-3 仮のボス**（済み。コミット `ce8ce93`）：
    - `BossComponent`（ヘッダだけ。`displayName`、既定 `BOSS`。保存する。版 26 の `hasBoss, bsName`）＝ボスの目印。動き・攻撃は普通の敵と同じ `OpponentComponent`（大きさ・HP・攻撃の値を Prefab で変える）。段階 7 でボスだけの行動をこの部品に足す。
    - **敵の攻撃の値を保存するようにした**（版 26 の `oppAtkRange, oppAtkDamage, oppAtkInterval`。版 25 以前は初期値 1.5m / 10 / 1 秒）。Inspector の Opponent の欄で編集でき、届く距離が止まる距離より短いと注意を出す（短いと、届かない所で止まって攻撃しない）。
    - HUD は `Editor/WaveOverlay`（`DrawWaveHud`。ウェーブの表示を `ViewportPanel.cpp` から移し、ボスの HP バーを足した）。ボス（`BossComponent` ＋ `HPComponent`）がいる間、`WAVE` の行の下に名前と HP バー（数字はバーの中）。現れたときに名前を大きく 2.5 秒。
    - 今のボスは `Data/Prefabs/BOSSVer2.prefab.json`（ユーザーが作った。モデル `Data/Model/EnemyModels/calibur__vgdc.glb`、グラフ `Data/Anim/Anima.animgraph.json`、ダメージ 39）。Stage の最後の Spawner（`spStop` 2・1体）がこれを出す。
    - **2026-11-18 時点の `BOSSVer2` には HPComponent と HitboxComponent が無い**（`hasHP` / `hasHitbox` が false）。この形だと弾が当たらず（`TraceShot` は HP の無い物を的にしない）、AI 仲間も狙わず、倒せないのでステージをクリアできない。HP バーも出ない。ユーザーに直し方を伝えた。→ **コミット `eed2f7c` で直った**（HP 402、Hitbox あり。頭の倍率 5.05）。
    - 5-3 で最初に試した 112MB のモデル（`Data/Model/EnemyBoss/Preview.glb`）は、GitHub の 100MB の上限を超えるので使わないことになった（リポジトリに無い）。大きいモデルを使うときは、上限と「初めて使う瞬間に読み込みで止まる」ことに気をつける。
  - **5-4 MP_Island で Stage を作る**（ユーザーが選んだ 2026-11-18。Stage は `Data/Model/Stage/MP_Island.glb` に変わった。コミット `652948a`）：
    - 調べて分かったこと：MP_Island は glTF のノード 2303 個を1つのメッシュにまとめると **約 72 万 5 千の三角形・サブメッシュ 2287 個**（草 ×892・木 ×323・花 ×319・石畳など）。海（`OcaenMesh`）は y = −5 で 3000 倍。島は約 100m 四方で、今の NavGrid（原点中心 60m 四方）に入りきらない。
    - **5-4a 当たり判定の BVH**（済み。コミット `652948a`）：`Physics/MeshBVH.h/.cpp`（新規）と `Physics/GroundQuery.h/.cpp`（中身を置き換え。関数の名前と引数は同じなので、呼ぶ側は変えていない）。
      - 前は `RaycastGroundColumn` / `RaycastMesh` が1回ごとに全部の三角形をワールドへ移して調べていた（MP_Island で Release 9.5〜15ms、Debug 113〜136ms。1 フレームに何回も呼ばれるので遊べない）。
      - BVH（三角形を箱の木に整理。UE の Chaos の静的メッシュの当たり判定と同じ考え方）。真ん中の位置で長い向きを半分ずつに分ける（`nth_element`）、葉は 4 個まで。**木はメッシュの空間で作り、線のほうをメッシュの空間へ移す**（行列は線の t を変えないので、t はそのままワールドの距離・高さ）。近い当たりは手前の箱から、地面は高い箱から見て、見つかった当たりの先の箱は見ない。
      - 作るのはそのメッシュを初めて調べるとき1回（`GroundQuery.cpp` が Mesh のアドレスごとに覚える。メッシュは MeshCache がアプリの終わりまで持つ）。MP_Island で作るのに Release 0.17 秒・Debug 2.8 秒（Play を始めた最初のフレームで止まる）。メモリは十数 MB。
      - 結果は前と同じ（ランダムな線で比べて食い違い 0。回転・拡大を掛けたワールド行列でも）。速さは MP_Island で 1 回 0.009ms（Release）・0.02〜0.04ms（Debug）、約 1100 倍。
      - `RaycastGroundColumn` に省略できる `maxY`（その高さより上の面は見ない）を足した。5-4b で呼ぶ側が使うようにした。
    - **5-4b 草・花・海を当たり判定から外す**（済み。コミット `f7751a2`。版 27）：
      - `MeshRendererComponent::noCollisionSubmesh`（サブメッシュごと。0 以外で「当たり判定なし」。見た目はそのまま。UE の No Collision。保存は `EntityDTO::mshNoCollision`。MeshDTO の形は変えていない）。
      - BVH が「三角形 → サブメッシュ」の表（`triSubmesh`）を持ち、`SubmeshSkip` を渡されたら葉でその三角形を飛ばす（BVH はメッシュごとに1つのまま）。`RaycastGroundColumn` / `RaycastMesh` の最後に省略できる `noCollision`（`const std::vector<uint8_t>*`）。
      - 呼ぶ側（Ally・Guide・Opponent の地面、Player の地面と壁、`WeaponTrace` の弾の線）が `&gm->noCollisionSubmesh` を渡す。**地面は「足元より上の決まった高さまでで、いちばん高い面」**を探すようにした（Ally・Guide・Opponent は +1.5m、Player は +目の高さ。前は「いちばん高い面」をもらってから捨てていたので、木の葉・橋の下で地面が見つからなかった）。
      - Inspector（MeshRenderer）：「当たり判定なし：N / M 個」、「名前に含む」欄（既定 `Grass,Flower,Ocean,Ocaen,Water`。カンマで複数・大文字小文字は区別しない）と「当たり判定を外す／戻す」ボタン（一覧を閉じたままでも使える）、一覧の各行に「当たり」のチェック（表示 ／ 当たり ／ 役割 ／ 名前）。
      - **サブメッシュの名前を「メッシュの名前 (ノードの名前)」にした**（`Assets/GltfMeshLoader.cpp`。ノードとメッシュの名前が同じか片方が空なら1つだけ）。島の草などはノードの名前が `FoliageInstancedStaticMeshComponent_10:0` で何の物か分からず、`Grass` で探しても 9 個しか見つからなかったため。設定は番号で保存しているので、名前が変わっても設定はそのまま。
      - 確かめたこと：MP_Island で 2287 個のうち 1220 個が外れる。島の外の海の点は「地面なし」になる。保存して読み直しても残る。
    - **5-4c NavGrid を島に合わせる**（済み。コミット `462a186`。版 28）：
      - `NavBoundsComponent`（ヘッダだけ。UE の NavMeshBoundsVolume。Entity の位置を真ん中にした箱 `halfX / halfY / halfZ`、`cellSize`（1m）、`maxStep`（登れる段差 1m。キャラは足元 +1.5m まで乗れるので、それより小さく）。保存する（版 28 の `hasNavBounds, nbHalfX/Y/Z, nbCell, nbStep`）。編集中は緑の線の箱（選んでいると明るい）。Inspector にマスの数。
      - **グリッドを作るのは Play を始めたとき・Scene が変わったときだけ**（`ViewportPanel::navDirty`。編集中は毎フレーム true にしておき、Play の最初のフレームで作る。`Engine::LoadPlayScene` が `RequestNavRebake()` を呼ぶ）。前は毎フレーム作り直していた。
      - 作るのは `Game/NavBake`（`BakeNavForWorld`。`ViewportPanel.cpp` が 900 行を超えないように分けた）：NavBounds が無ければ今までどおり原点中心の 60m 四方で NavObstacle だけ。あれば箱の範囲で `EngineNavGrid::Bake(world, 地面の関数, NavGroundSettings)`。
      - `EngineNavGrid` は地面の調べ方を知らない（`NavGroundFn` を受け取る。依存を逆にした）。マスの真ん中の地面（表示中の MeshRenderer、当たり判定なしは除く、箱の上より上の面は見ない）が無い・箱の底より低い（海の底の床）ものを塞ぎ、上下左右の隣との段差が `maxStep` より大きいものも塞ぐ（崖。木・岩もここで塞がる）。経路の点の高さはマスの地面の高さ（`CellCenterWorld`）。
      - 確かめたこと：島に合わせた箱（中心 (−52, 4, −52)、半分 54, 10, 54 → 108 × 108 マス）で 41% が歩ける。ロボットから2つ目の止まる場所への経路が見つかる。作る時間は Debug 0.07〜0.1 秒（島の BVH を初めて作るときはさらに 2.8 秒）。
      - 制限：2D のグリッドなので上下に重なった道は1つだけ。1m より細い道は塞がることがある。段差は上下左右だけで見る。プレイヤーは経路探索を使わないので海へ歩いていける。NavGrid パネル（エディタ）は Play のグリッドとは別。
      - **島の位置**：MP_Island2 のメッシュは Entity の位置 (−52.6, 0, −51.8) から ±50m ほど＝**ワールドの x −102〜+5・z −102〜+5 あたり**。原点（ロボット・プレイヤーの場所）は島の北東の角。地面はだいたい −6〜+12m。
    - 2026-11-20 時点の Stage：島は `Data/Model/Stage/MP_Island2.glb`（ユーザーが入れた。ノード 2272・三角形 約 71 万 5 千・サブメッシュ 2254。草・木・花は同じ）。y = −8 に 1500 × 1500 の立方体（海の底の床）。MP_Island2 の「当たり判定なし」は 1215 個（コミット `11a8a8a`）。
    - **5-4d Stage を置く**（済み。コミット `33ce1fd`。2026-11-22）：
      - 決め方：Play と同じ `BakeNavForWorld` で島の NavGrid（0.5m）を書き出し、スタートから歩ける所を Dijkstra で調べた（いちばん遠い所まで約 180m）。止まる場所は周り 6m に歩けるマスが多い所、道は止まる場所の間の最短経路を見通しで間引いた点（ロボットは壁を避けないので、各区間の直線が歩けるマスだけを通る）。Spawner は自分の止まる場所から歩いて 11〜17m で、ほかの止まる場所よりはっきり近い所。作業用の道具（`RoutePlanner.cs`）はリポジトリに入れていない。
      - 止まる場所：STOP 1 (−13.8, 0, −43.8)・STOP 2 (−41.3, 5, −68.3)・STOP 3 (−79.8, 10, −91.8)・STOP 4 ボス (−92.8, 10, −75.3。南西の高台の広場)。経由点 18 個（`Guide 00`〜`17`）、道は約 172m。Spawner は `Spawner 1`〜`3`（Enemy）と `Spawner 4 (Boss)`（BOSSVer2）。NavBounds は (−50, 4, −50)・半分 (57, 10, 57)。GameRule の Entity から Spawner を外し、`GameRule2` と前の経由点 3 個を消した。
      - **敵の数は今は 5 / 6 / 8・ボス 1（各ウェーブ 1 回）**。ユーザーが選んだ（2026-11-22）。1 ステージは約 3〜4 分の見込み（机の上の見積もり）で、10 分には短い。数は武器（モデルが決まってから）とアビリティ（段階 6）で手ごわさが変わるので、段階 8 で調整する。長くする案は「止まる場所で小さい波を続ける」（Spawner のウェーブ数・増え方。例 2 回 5→7 / 3 回 6→8→10 / 3 回 8→10→12）。
      - 作業用フォルダで確かめたこと：経路はすべて見つかる。自動で進めるテスト（ロボットの速さ 5）で、4 か所で止まり、敵 19 体とボスが詰まらずにパーティーまで来て、結果が CLEAR。本当の速さでの時間と、エディタの画面の見た目は未確認。
      - BOSSVer2 に HP と Hitbox が無いとクリアできなかった（テストでは複製の Prefab に足した）。`eed2f7c` で Prefab に足された。
  - **5-5 Result の画面**（ユーザーが選んだ 2026-11-22：基本の結果＋チームの成績（倒した数・与えたダメージ・回復量）＋ボタン 3 つ）：
    - **5-5a 結果の基本**（済み。コミット `eed2f7c`）：
      - `Editor/ScreenOverlay.h/.cpp`（新規。`DrawScreenUI(dl, world, flow, overlayView)`）：Title・ロール選択・Result の画面の描画を `ViewportPanel.cpp` から移した（839 → 781 行）。文字に黒い影。
      - `GameFlow` に結果の項目：`LoseReason`（None / PlayerDead / PartyDown。並び順を変えない）、`lastRole, lastStopsReached, lastStopCount, lastBossDefeated, lastLoseReason`。UE の GameState の試合結果に当たる（Scene が変わっても残るので GameFlow に置いた）。
      - `GameRuleComponent`：負けの理由を覚え、敵の中にボス（`BossComponent`）が出てきたかを数える（`seenBoss`）。決着したフレームに1回だけ `WriteResult` で GameFlow に書く（案内ロボットを探すのもこの1回だけ）。
      - Result の画面：`CLEAR` / `GAME OVER`、負けの理由（「プレイヤーが倒れた」「3人とも戦えなくなった」）、ロール（名札と同じ色）、タイム（分:秒）、`到達 WAVE n / N`（HUD と同じ数え方。ロボットのいない Scene では出さない）、ボスを倒したら金色で「ボス撃破」。
      - 作業用フォルダで確かめたこと：Stage を自動で進めて、クリアの画面と負けの画面（2 か所目で 3 人とも倒れる）を撮った。手で遊ぶ確認・Release は未確認。
      - 気づいたこと：Result の Scene の真ん中に灰色の立方体（Entity `Enemy3.glb`）があり、文字に重なる。Result のボタンの行き先が `Title` だったのは 5-5c で直した。
    - **5-5b チームの成績**（済み。コミット `86b576b`）：
      - `Game/MatchStats.h`（新規・ヘッダだけ）：`MemberStats`（`kills, damage, healing`）と `MatchStats`（`members[kRoleCount]`＝ロールの番号で引く決まった大きさの配列、`active`、`Reset()`、`ForRole()`）。`GameFlow::stats` に持つ（UE の PlayerState の試合の成績。Scene が変わっても残る）。
      - 0 に戻すのは Stage の始め（`PartySetupComponent` がプレイヤーにロールを付けた直後。RETRY で戻ったときも）。`active` が false（PartySetup の無い Scene）なら数えない・表を出さない。
      - ダメージととどめは `ApplyShotDamage`（プレイヤーも AI 仲間も通る1か所）で、撃った人（`ctx.self`）の `RoleComponent` のロールに足す。相手が `Enemies` の陣営で、当たる前の HP が残っているときだけ。ダメージは残りの HP までしか数えず、HP が 0 をまたいだ弾を「とどめ」にする。撃った人のロールは当たったときだけ調べる。
      - 回復量は Player と Ally の Support の回復の処理で、実際に増えた HP（満タンを超えた分は入らない。AI の Support が自分を回復した分も入る）。
      - Result（`ScreenOverlay.cpp` の `DrawTeamStats`）：`到達` の下に表（成績 ／ 倒した数 ／ ダメージ ／ 回復量）。行は Tank / DPS / Support の順でロールの色、プレイヤーの行に `YOU` と明るい帯。数字は右そろえ、回復量が 0 より大きければ緑。表があるときは全体を上に詰め、題名を 48px にする（ボタンがはみ出ないように）。
      - 作業用フォルダで確かめたこと：Stage を自動で最後まで進め、倒した数の合計 20（敵 19＋ボス）、ダメージの合計 2302（全部の敵の HP と同じ＝撃ちすぎた分は入っていない）、回復量は Support だけ。撃った人とロールの対応も記録で確かめた。
      - 制限：受けたダメージ・起こした回数・ダウンした回数は数えない（`MemberStats` に足せば増やせる）。PartySetup の無い Stage を遊ぶと、前の Play の成績が表に出る（今の Stage には PartySetup がある）。
    - **5-5c ボタン 3 つ**（済み。コミット `05c1590`。版 29）：
      - `ScreenUIComponent` に `button2Text / button2Scene / button3Text / button3Scene`（保存は版 29 の `uiButton2, uiNext2, uiButton3, uiNext3`。版 28 以前は空のまま読む）。Inspector の ScreenUI の欄に「ボタン 2・3 の文字・Scene」。
      - `ScreenOverlay.cpp`：文字と Scene の両方が入っているボタンだけを横に並べて真ん中にそろえる（幅は 220px まで、狭ければ縮める）。空なら今までどおり1つ。Enter は並んだ中の1つ目。ロールを選ぶ画面（`roleSelect`）では使わない。
      - Result の Scene（`ResultUI`）：「もう一度」→ `Stage`、「ロール選択」→ `RoleSelect`、「タイトル」→ `Title`（ユーザーが Inspector で設定）。「もう一度」は Stage へ行くだけで同じロールになる（`GameFlow::playerRole` が残る。既定に戻るのは Play を始めたときだけ）。成績は PartySetup が 0 に戻す。
      - 作業用フォルダで確かめたこと：3 つのボタンを保存・読み直して残る（日本語も）、版の古い Title.json はボタン1つのまま読める、Result に3つ並ぶ画面。ボタンを押して切り替わるのはユーザーが確かめた。
- **見た目：ロールのモデルと武器**（2026-12-14 にユーザーが始めた。段階 6 より先に、画面の変化が見える所から）：
  - モデル：`Data/Model/ATK`（ATK.glb＋Rifle.glb）＝DPS、`SUP`（SUP.glb＋Sniper.glb・SupWeapon.glb）＝Support、`TANK`（TANK.glb＋Wrench.glb）＝Tank。3体は同じ 24 本の骨で、右手の先に武器用の骨 `WeaponContainer` がある（骨は 1.8 倍に拡大されている）。構え・走り・撃つ・リロード・倒れる・起こすのクリップは各モデルに入っている（ATK は `machinegun_*`、SUP は `infantry_*`、TANK は `knife_*`）。読み込みで左右が反転するので左手持ちに見える（直すと全モデルに影響するので、そのまま）。
  - ユーザーが合意した形：Tank は見た目だけ Wrench で攻撃は今の弾のまま（殴る攻撃はロールの武器を決めるとき）、Support はふだん Sniper・回復中だけ SupWeapon、一人称は武器だけをカメラに付ける（腕は出さない）。
  - **見た目-1**（済み。コミット `98df9d7`。Scene の版 32）：`WeaponModelComponent`（ヘッダだけ。`meshPath, boneName, offsetPos, offsetRot, scale, fpPos, fpRot, visible`）＝武器を骨に付けて見せる（UE のソケット＋AttachToComponent）。武器を別の Entity にしない理由：表示中の MeshRenderer はすべて壁・地面になり、自分の弾が武器に当たる。描くのは `RenderSystem::RenderWeapons` / `RenderShadowWeapons`（骨の行列から拡大を取り除く。`SkinnedMesh::firstPerson` のときはカメラに付け、影は落とさない）。Inspector の欄は `Editor/WeaponModelInspector`（`InspectorPanel.cpp` は呼ぶだけ。901 行）。向きの初めの値：銃 3 つは回転 (0, 90, 90)、Wrench は (0, 0, 90)。グラフ `Data/Anim/ATK・SUP・TANK.animgraph.json`（根が LayeredBlend。下半身＝構え／走り、`Bip001-Spine` から先＝構え／撃つ、どちらにも倒れる・起こす）。確かめたこと：Debug と Release のビルド、保存の往復で全項目が残る、版 31 以前の Prefab が読める、3ロールの構え・走り・倒れる・一人称の画面。撃つ・走りながら撃つ・Wrench を振る動きもコミットの後に確かめた。**Shader はふつうの Toon（既定の値）を使う**：今のロボット（Ally・Player の Prefab）の Shader は金属とテクスチャの単純化が入っていて、兵士のモデルに使うと服が白っぽい金属になる。コミットされた `Look_DPS.prefab.json` はグラフと Shader が空だったので、3ロール分の Prefab を作って渡した（`Claude_deliver/look-1/Data/Prefabs`）。
  - **見た目-2**（2026-12-14 に渡した。`Claude_deliver/look-2`。保存の版は変えない。**Prefab 3 つはコミット `c620f87` に入ったが、`PartySetupComponent.cpp` のコードはまだ入っていない**。見た目-3 と一緒に貼ってもらう）：ロールごとの着せ替え用 Prefab 3 つ（`Data/Prefabs/Look_Tank` / `Look_DPS` / `Look_Support`。SkinnedMesh・Animator・Shader・WeaponModel・Hitbox だけを持ち、Scene には出さない）。パスの表は `PartySetupComponent.cpp` の `LookPrefabPath` の1か所。Stage の始めに `ApplyRoleLook` が、Prefab を関数の中だけの World に出し、その5つの Component を複製してプレイヤーと AI 仲間に入れ替える（`SkinnedMesh::firstPerson` は元の値に戻す。Prefab が読めなければ今までの見た目のまま、VS の「出力」に理由）。当たり判定は兵士の背丈（胴 0.3〜1.2・太さ 0.3、頭 1.5・0.2）。Player・Ally の Prefab の見た目は、読めなかったときの代わりとして残る。確かめたこと：Debug と Release のビルド、Stage を3ロールで始めて、プレイヤーと仲間2人のモデル・武器・グラフ・当たり判定がロールどおり、一人称の武器、3人が並ぶ画面。
  - **見た目-3**（2026-12-14 に渡した。`Claude_deliver/look-3`。Scene の版 33：`wmHealMesh, wmRecoilBack, wmRecoilUp, wmSway`）：`WeaponModelComponent` に `.cpp` を足した（Update は Play 中だけ）。①持ち替え：`healMeshPath` があれば、回復している間（`IsHealing`。途切れても 0.3 秒は替えない）だけその武器にする。②一人称の動き（手続き型アニメーション。クリップは使わない）：反動は `RoleComponent::weaponState.ammo` が減ったら「撃った」とみなす（撃つ側は見た目を知らなくてよい）、リロード中は下げる、持ち替えは下げて替えて上げる、歩きの揺れは位置の変化から速さを求める。③銃口：`RenderSystem` の `MuzzleOf` がモデルのいちばん前の頂点から求め（モデルごとに1回）、描くときに `muzzlePos` に残す（一人称はカメラから見た位置）。`ViewportPanel` の `gunTip` が、仲間の弾の線と回復の線の始まりに使う。弾の当たりの計算（撃つ位置）は変えていない。確かめたこと：Debug と Release のビルド、保存の往復、版 32 の Prefab が読める、Stage で反動・リロード・持ち替え・線の始まりの画面。
- **画面に出すゲームの文字**：「**蘇**」は ImGui の日本語の範囲（`GetGlyphRangesJapanese`）に入っていない（「?」になる。`imgui_draw.cpp` の表で確かめた）。HUD では「起こす」と書く。ほかの漢字も、HUD に新しく使うときは範囲に入っているか確かめる（仲・間・助・待・長・押は入っている）。

### コードを調べて分かったこと（新しいゲームで効いてくる所）
- **「プレイヤー＝`PlayerComponent` を持つ最初の Entity」という前提が5か所**：カメラ（`ViewportPanel::DrawUI`）、HUD（同 オーバーレイ）、敵が狙う相手（`OpponentComponent`）、負けの判定（`GameRuleComponent`）、Play 開始時の一人称の設定（`Engine.cpp`）。**AI 仲間には `PlayerComponent` を付けない**。
- **敵はプレイヤーしか狙わない**（追跡も攻撃も）。AI 仲間も狙わせるには陣営（味方／敵）の考え方が要る。
- **プレイヤーの射撃は「Hitbox を持つ物すべて」に当たる**（味方撃ちが起きる）。また、**敵以外で HP が 0 になった物はその場で `DestroyEntity` される**（`PlayerComponent.cpp` の射撃の処理）。AI 仲間に HP・Hitbox を付ける前に、ここを直す（ダウンの仕組みとぶつかる）。
- **プレイヤーの HP が 0 で即ゲームオーバー**（`GameRuleComponent`）。→ 段階 4 で直した（`LifeStateComponent` を持つときは、プレイヤーが Dead か3人とも戦えないとき）。
- **射撃の処理は `PlayerComponent::Update` に直接書いてある**。AI も同じ撃ち方をするなら、先に共通の処理として外に出す。→ 2-1 で `Game/WeaponTrace` に出した。
- **`SpawnerComponent` は「全滅で次のウェーブ」までできている**（資料の「追加が必要」は誤り）。足りないのは、ウェーブごとに違う敵を出すこと（今は1つの Spawner に Prefab 1種類）と、最後のボス。
- `HPComponent` は `hp` と `maxHp` だけで、敵も使う。ダウン・死亡・蘇生の状態は別の部品に分けるのが安全。
- 選んだロールは `GameFlow`（Scene をまたいで残る）に持たせて、ロール選択の画面から Stage へ渡せる。
- 経路探索のグリッドは Play 中に毎フレーム作り直している（原点中心の 60m 四方で固定）。AI の追従には使えるが、ステージを広くするなら直す。

### 決まっていないこと（資料の 12章）
キャラの見た目、各ロールの武器・能力の中身（武器の種類・装弾数・リロード時間はモデルが決まってから）、通常の敵の種類と数、ULT のゲージの量と増え方、ウェーブごとの敵の数（ウェーブ数は 3＋ボスに決まった。今は仮に 5 / 6 / 8・ボス 1 で、段階 8 で調整する）、ボスの攻撃の中身、集合の指示（将来）、TPS（必要になったら）。**決まっていないことは勝手に決めず、案を出してユーザーに選んでもらう。**

---

## 1. 絶対に守るルール

1. **GitHub へ push / commit しない。** Git の更新はユーザーが自分で行う。
2. **ソースコードを直接編集しない。** 変更は「貼り付け用のコード」か「差し替え用のファイル（作業用フォルダで作って送る）」として提示し、ユーザーが自分で適用する。
   - **渡すファイルは `C:\Users\2240192\Desktop\Claude_deliver\<ステップ名>\` に置き**（`Source\Engine\` と同じフォルダ分け。リポジトリの外）、ファイルとしても送る。作業用フォルダ（Temp の下）はユーザーのエクスプローラーから見えない（2026-11-17）。
   - ファイルを読む・検索する・ビルドして原因を調べる、は行ってよい。
   - 誤って編集した場合は、すぐ元に戻して報告する。
   - 説明用の文書（この CLAUDE.md など）は、頼まれたら直接書いてよい。
3. **`.vcxproj` の設定を変えない。** 新しいファイルは、ユーザーが Visual Studio のソリューションエクスプローラーから追加する。ライブラリが要るときは `#pragma comment(lib, "...")` で済ませる（例：`winmm.lib`）。
4. **新しい `.cpp` のファイル名は、フォルダが違っても重複させない。**
   - obj は1つのフォルダにまとめて出力されるので、同名の `.cpp` があると衝突する（MSB8027 / LNK4042 / LNK2019）。
   - 提案前に `Source/` 全体を検索して確認する。
   - `EngineSkybox`、`EngineShadowMap`、`EngineNavGrid` の `Engine` は、旧コードとの衝突を避けるために付けた名前（旧コードは削除済みだが、名前はそのまま使う）。
5. **ユーザーが付けた名前を使う。** `PlayerComponent`、`OpponentComponent`、`HPComponent` など。勝手に別名にしない。

---

## 2. コードを出すときのルール

- **小さいステップに分ける。** 1ステップごとにビルドと動作確認ができる大きさにする。大きい機能は「〇-1 / 〇-2 …」と分け、最初に全体の分け方を示す。
- **どのファイルの、どこに入れるかを具体的に書く。**
  - 「〇〇の行の直後」「〇〇の閉じ `}` の前」のように、基準になる行を示す。
  - **波かっこの内側か外側か**を必ず明記する（ループの中か外か、ポップアップの中か外か、`namespace uel` の中か、など）。
  - 範囲を差し替える場合は「どこからどこまで」を示し、**消してはいけない行**（直後の `End()` や `Update` 呼び出しなど）に注意を促す。
- **変更が多いファイルは、ファイル全体を出す。** 部分的な指示が3〜4か所を超えるなら全体のほうが安全。全体を出すときは、**元のファイルと同じ文字コード・改行**で作る（3章）。
- **既存のファイルに手を入れる前に、今の中身を読む。** ユーザーが名前や構成を変えていることがある（コミット前の変更もある。`git status` を見る）。
- **最後に確認手順を書く。** 何をして、どうなれば成功かを番号付きで。
- **既知の制限や割り切りも書く。**
- **行を足す指示の見本には、足す行だけを載せる。** 前後の行も見せるときは「追加後はこうなる」と明記し、すでにある行（`ImGui::End();` など）が二重に貼られないようにする。
- **1ファイルは 900 行以内を目安にする。** 超えそうなら、役割ごとに別ファイルへ分ける案を出す（今いちばん長いのは `ViewportPanel.cpp` の約 820 行と `InspectorPanel.cpp` の約 800 行。2026-11-20）。
- 説明は日本語。コード中のコメントも日本語でよい（`.hlsl` / `.hlsli` も、**UTF-8（BOM なし）で保存するなら**日本語コメントでよい。理由は9章）。

### 設計・提案の方針
- **企業（ゲーム会社）で実際に使われている技術・設計を使う。** 自己流の仕組みより、業界で通じる手法（UE や Unity にある考え方、よく知られた設計パターンなど）を選び、「実際の現場ではこう呼ばれている／こう作られている」も添える。
- **動作に支障が出ない範囲で、最初から軽量化を含んだコードを出す。** 毎フレーム無駄な処理をしない（毎フレームの検索・文字列の生成・メモリ確保を避ける、結果を使い回す、間隔をあけて処理する、など）。ただし読みやすさや正しさを崩してまで細かく最適化しない。軽量化した所と理由は説明に書く。
- **設計の理由・良い点・悪い点・制限を説明する。** ユーザー本人が面接で設計の意図を説明できることを重視する。
- **実装済み・再利用する物・新しく作る物・決まっていない物を区別して書く。**
- **大きい機能は、最初に全体の計画と小さな実装の順番を示し、ユーザーが合意してからコードを出す。** 一度に大量のコードを出さない。
- 最初から高度な AI や複雑なボスを作らない。3人チームで戦闘が成り立つ最小の形を完成させてから広げる。

### 複数のセッションで作業するときの決まり
ユーザーは分野ごとにセッションを分けて、**同じフォルダ（同じ作業ツリー）**を触っている（2026-11-09 時点：ゲームの「リポジトリ確認」、「Shader コーディング」、「Animation コーディング」。2026-11-30 時点：ゲーム・Shader・Animation・AI）。セッションは、ほかのセッションでの変更を自動では知らない。CLAUDE.md を読むのもセッションの開始時だけ。

- **担当のフォルダ**
  | セッション | 主に触る所 |
  |---|---|
  | ゲーム | `Components/`、`Game/`、ゲーム用の Prefab・Scene、HUD と画面（`Editor/` の `GuideOverlay` `WaveOverlay` `ScreenOverlay`） |
  | Shader | `Shader/`、`Graphics/` |
  | Animation | `Animation/`、`Systems/AnimationSystem`、アニメの編集画面（`AnimEditorPanels` と `AnimGraph*`）、`Serialization/AnimGraphSerializer` |
  | AI | `AI/`（今は `EngineNavGrid`）、12章の AI Editor で作る物（`AI/` の下の Blackboard・BT など、`Editor/` の AI の画面）。※ **AI 仲間の判断（`AllyComponent.*` と Ally の Task・Service）は AI のセッションが持つ**（移す間も移した後も。2026-11-30 にユーザーが決めた。12章）。敵（`OpponentComponent`）は今までどおりゲームのセッション |
- **共通のファイル**（`InspectorPanel.cpp`、`StageSerializer.cpp`、`ViewportPanel.cpp`、`Engine.cpp`、`EngineConfig.h`、`CLAUDE.md`）を触る作業は、**同時に2つ進めない**。
- **作業を始める前に、今のファイルを読み直す**（`git status` と `git log` も見る）。セッションの途中でも、ユーザーがほかのセッションの変更を貼っていることがある。覚えている中身を前提に指示を書かない。
- **1つの変更を貼ってもらったら、すぐコミットしてもらう**（コミットはユーザーが行う）。ほかのセッションの作業に移る前にコミットされていると、どの変更がどこから来たか分かり、戻すこともできる。
- **保存の版**（Scene の `kSchemaLatest`、Environment の `kEnvSchemaLatest`、グラフの `kAnimGraphVersion`）**を上げるのは、一度に1つのセッションだけ。** 上げる前に今の値をファイルで確かめ、上げたらコミットしてもらってから次の作業へ。2つのセッションが同じ番号を使うと、違う項目が同じ版になり、古いファイルの読み込みが壊れる。
- **CLAUDE.md は、直す直前に読み直す。** 各セッションは自分の章だけを直す（ゲームは0章・5章・7章、AI は12章（AI Editor）、Animation は6章、Shader は9章。共通の章（1〜4、8、10、11）は、必要な行だけを足す）。ほかのセッションが書いた内容を消さない。
- **ほかのセッションでできた物に気づいたら**（CLAUDE.md に無いファイルや機能、未コミットの変更など）、前提をユーザーに確かめ、CLAUDE.md の該当の章に足す（2026-11-09 に、LayeredBlend・エイムオフセットが CLAUDE.md に書かれていなかったことがある）。
- ユーザーがほかのセッションに戻るときは、最初に「CLAUDE.md の〇章を読み直して。前回から〇〇が変わった」と伝えてもらうとよい。

### 分野をまたぐ作業の引き継ぎ（2026-11-30 にユーザーが決めた）
これからは「攻撃した瞬間」のように、1つの出来事に**ゲームの処理・アニメ・音・エフェクト・シェーダー・AI**がまとめて関わる作業が増える。1つのセッションが全部を作らず、分野ごとのセッションで分けて作る。

- **自分の担当の所だけを作る。** ほかのセッションの担当（上の表）に入る所まで来たら、そこで止めて、ユーザーに **「ここから先は〇〇のセッションで作ってください」** とはっきり伝える。ほかの分野のファイルを、ついでに作らない。
- **伝えるタイミング**：自分の担当の分を貼ってもらい、**コミットされた後**（コミットの前に次のセッションへ移ると、どの変更がどこから来たか分からなくなる）。作業の計画を出す時点で、どこで引き継ぐかが分かっているなら、計画の中にも書いておく（例：「5-5b はゲームのセッションで最後まで。音とエフェクトは無し」「6-2 の後半はエフェクトのセッションで」）。
- **つなぐ所（境目）は、先に作る側が用意する。** たとえば、ゲームが「撃った・当たった・倒した」の出来事を出す入口（関数・イベントの名前と、呼ばれるタイミング・渡す値）を作り、アニメ・音・エフェクトのセッションはそこに見た目と音を付ける。UE の GAS の **Gameplay Cue**（出来事の名前に演出をつなぐ）や **Anim Notify** と同じ考え方で、ゲームの処理は演出を知らなくてよい形にする。出来事を伝える仕組みそのもの（イベントの形）は、最初に必要になったときに案を出してユーザーと決める（決まっていない）。
- **ユーザーがそのまま次のセッションに貼れる文**を添える：
  ```
  【〇〇のセッションへ】CLAUDE.md の〇章と、11章「セッション間の引き継ぎ」を読み直してください。
  済んだこと：（何を作ったか。コミット xxxxxxx）
  してほしいこと：（作る物）
  つなぐ所：（ファイル・関数やイベントの名前・呼ばれるタイミング・渡す値）
  確かめ方：（何をして、どうなれば成功か）
  ```
- **引き継ぎは CLAUDE.md の 11章「セッション間の引き継ぎ」の表にも書く**（どのセッションから・どのセッションへ・中身・状況）。受けた側は、作ってコミットされたら「済み」にする。セッションは CLAUDE.md を開始時にしか読まないので、表に残しておけば、後から開いたセッションも気づける。
- 引き継いだ先のセッションがまだ無い分野（エフェクト・音など）は、ユーザーにそのセッションを作るかを聞く。作らない間は、表に「受けるセッションなし（保留）」と書いておく。

### 増やすとよいセッションの案（2026-11-30。作るか・いつ作るかはユーザーが決める）
| 分野 | 担当する所 | 要る時期 | 今の状態 |
|---|---|---|---|
| **エフェクト（VFX）** | パーティクル（マズルフラッシュ・着弾の火花・倒したとき・回復の光・ボスの予備動作の目印）、弾の軌跡、弾痕（デカール）。新しいフォルダ（例：`Effects/`）と、その描画（ビルボード・加算合成のシェーダは Shader のセッションと相談） | 段階 6〜8（アビリティ・ボスの予備動作で「見て分かる」ことが要る） | 仕組みが無い（今の弾の線・回復の線は ImGui で描いた HUD） |
| **サウンド** | 音の読み込みと再生（XAudio2 が候補）、3D の音（距離・左右）、同時に鳴る数の制限、BGM、音量の設定。新しいフォルダ（例：`Audio/`） | 段階 8（ただし撃った手応えに大きく効くので、早めでもよい） | 仕組みが無い |
| **UI / HUD** | ゲーム用の HUD と画面（今は ImGui で描いている `*Overlay`）。画像・アイコン・HUD のアニメーション、解像度に合わせた配置、アビリティのクールダウン表示 | 段階 6（クールダウン表示）〜8 | ImGui の HUD（ゲームのセッションが持っている） |
| **軽量化（パフォーマンス）** | 重さの計測（Release で ms。入っているが使っていない Tracy も候補）、描画の無駄（見えない物を描かない・まとめて描く・遠くを軽くする）、ゲームの処理の無駄。**計測と原因の切り分けを担当し、直すのは担当のセッションに引き継ぐ**（直し方が小さければ自分で直す） | いつでも（MP_Island の約 72 万三角形を毎フレーム描いているので、早めに一度測るとよい） | 測るのは手作業 |
| 物理・当たり判定 | `Physics/`、骨に付いて動くヒットボックス、キャラ同士の押し合い、トリガ（範囲に入ったら） | 段階 7（ボスの範囲攻撃・突進） | BVH のレイと、体の中心線に固定したヒットボックスだけ |
| レベル・調整 | Stage の配置、敵の数・難易度、1 ステージの長さ | 段階 8 | ゲームのセッションが兼ねている（分けなくてもよい） |
- 優先するなら：**エフェクト → サウンド**（攻撃の手応えに直結し、段階 6 からすぐ要る）→ UI → 軽量化（まず計測だけ）→ 物理。
- 新しいセッションを作ったら、上の「担当のフォルダ」の表と「各セッションは自分の章だけを直す」の行に足し、その分野の章を CLAUDE.md に作る。

### 画面に出す文字（ImGui）
- **エディタの説明・ボタン・メッセージは日本語にする。** 文字列は必ず **`u8"..."`** で書く（Shift-JIS のファイルでも UTF-8 BOM のファイルでも正しく出る）。
- **英語のまま残すもの**
  - **ウィンドウ名**（`"Hierarchy"` `"Inspector"` `"Viewport"` `"Asset Browser"` `"Environment"` `"Animation"` `"Anim Graph"` `"NavGrid"`）。`imgui.ini` のドッキング配置がウィンドウ名で保存されているので、変えると配置が崩れる。`"日本語###ID"` の形でも一度崩れる。
  - ImGui の ID（`"##name"`、`PushID("cmp_player")`、`BeginChild("ag_canvas")`、`OpenPopup("AddComponentPopup")` など）とドラッグ＆ドロップの種類（`"ASSET_GLB"` など）
  - データとして保存・比較する文字列（ノードの型名 `"Clip"` `"BlendSpace1D"` `"StateMachine"`、パラメータの型 `Float / Bool / Trigger`、既定の名前 `"Idle"` `"Hit"` `"Param1"` など）
  - Component 名・型名など、コードと対応する用語（`PlayerComponent`、`Any` など）
- 文字が欄からはみ出すときは、短い言い方にするか、`TextWrapped` にする。フォントが 18px なので、13px 前提で決めた幅（`SetNextItemWidth(66)` など）は足りないことがある。

### 出す前に、作業用フォルダで確かめる
- 今の作業ツリーのファイルに変更を当てた複製を、**リポジトリの外の作業用フォルダ**に作ってビルドする。スクリプトは**絶対パス**で書き、リポジトリには書き込まない。終わったら `git status` でリポジトリが変わっていないことを確かめる。
  - `Source/`・`Shader/`・`Game.vcxproj` を複製し、`.vcxproj` の中の `External\...` を絶対パスに書き換え、DirectXTex の `ProjectReference` を消して、`MSBuild Game.vcxproj /p:SolutionDir=<複製先>\` でビルドする（Debug、必要なら Release も）。新しい `.hlsl` を足すときは、複製の `.vcxproj` にだけ `FxCompile`（`ShaderType` 付き）を足す。
  - 画面を確かめるときは、`Data/Anim`・`Data/Prefabs`・`Data/Model`・`Data/Font`・`Json` と `imgui.ini` も複製して起動し、スクリーンショットを撮る（ウィンドウを 1920×1040 にして `PrintWindow`）。**データは複製し直してから比べる**（古い複製の Prefab が Unlit のままで「影が消えた」と誤認したことがある。Prefab のインスタンスは Scene ではなく Prefab の内容で作り直される）。
  - 確認のための仮のコード（起動時に Entity を選ぶ、90 フレーム後に Play を始める、など）は**複製にだけ**入れ、渡すファイルには入れない。
  - HLSL を変えたときは `fxc` でも検証する。式を変えないつもりの整理なら、前後を `fxc /Fc` で逆アセンブルして、命令の行（コメント行を除く）が一致することを確かめる。
- 「どこまで確かめたか（ビルドだけ／画面で確認／Play 中は未確認、など）」を必ず書く。

### エラー報告を受けたときの進め方
- まず実際のファイルを読み、必要ならビルドして、**本物のエラーとそうでないものを切り分ける**。
- ビルド（読み取り目的。成果物は `bin\x64\Debug\Game.exe`）：
  ```
  "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" Game.sln /t:Build /p:Configuration=Debug /p:Platform=x64 /m /nologo /v:m /clp:ErrorsOnly
  ```
- **無視してよい表示**（コンパイルエラーではない）：
  - 「関数定義が見つかりません」「〇〇があいまいです」→ IntelliSense の古い情報
  - cereal / rapidjson / ImGui の「メンバー変数が初期化されていません (type.6)」、`switch` のフォールスルー (es.78) → 外部ライブラリへのコード分析警告
  - 作業用フォルダでビルドしたときの MSB8029（一時フォルダに出力している、という警告）
- **本物として扱う表示**：「識別子が見つかりませんでした」(C3861) などコンパイラのエラー、「移動元のオブジェクトを使用 (lifetime.1)」（実際のバグを指していたことがある）

### これまで実際に起きたミス（指示を書くときに防ぐ）
| 起きたこと | 原因 | 防ぎ方 |
|---|---|---|
| アサート「Mismatched Begin/End」 | 範囲差し替えで `ImGui::End();` まで消えた | 差し替え範囲の終わりを明示する |
| `ImGui::End();` が2つになった | 「3行追加」の見本に、元からある `End()` まで載せた | 足す行だけを載せる。関数が短いなら関数ごと差し替える |
| Play中に何も動かない・画面が水色1色 | 行を直すとき、下の `c->Update(ctx);` が消えた | 直す行の前後も含めて示す |
| メニュー項目・描画が出ない | `BeginPopup` や `for` の外／中の置き間違い | かっこの内外を明記する |
| 保存されない項目がある | `push_back(std::move(ed))` の後に値を書いた | 登録は必ず最後、と書く |
| 構文エラーが大量に出る | 余分な `}` が1つ残った | 差し替え後のかっこの数を確認する |
| 宣言が見つからない | `.h` への宣言追加が抜けた | `.h` と `.cpp` をセットで示す |
| Inspector の「+ コンポーネントを追加」が途中に挟まった | チェックリストに「`ImGui::End();` より前に足す」と書いていた | 足す場所は「`+ コンポーネントを追加` より前（ScreenUI の後ろ）」（7章） |
| ファイルを分けたら `min` が見つからない | 元のファイルでは `d3d11.h` 経由の Windows の `min` マクロに頼っていた | `(std::min)(a, b)` と書き、`<algorithm>` を include する |
| ドッキングの配置が崩れた | ウィンドウ名を日本語にした | ウィンドウ名は英語のまま |
| 起動時にアサートで止まる | `AddFontFromFileTTF` に存在しないフォントを渡した | 先に `std::filesystem::exists` で確かめる |
| `Illegal character in shader file`・`unexpected #endif`・「型 〇〇 を解決できません」 | VS で `.hlsl` を新規作成して中身を貼り付けたら、UTF-8 BOM 付き（や Shift-JIS）で保存された | コードは本文に全部載せる（ユーザーは VS で追加してコピペする）。HLSL は「貼った後、エンコード付きで保存 → UTF-8 シグネチャなし」まで手順に書き、確かめ方も添える（9章） |
| `'lod' が宣言されていません`・`no matching 1 parameter function`（M-4） | 「`return ...` の1行を差し替え」と指示したが、すぐ下に似た `return` 行があり、違うほうを差し替えた | 似た行が近くにあるときは1行の差し替えにせず、**関数ごと**差し替える |
| 「上半身のレイヤーは無い」と思い込んだ | ほかのセッション（Animation）で作った機能が、CLAUDE.md に書かれていなかった | 作業の前に実際のファイルを読む。新しい物に気づいたら CLAUDE.md に足す（2章「複数のセッションで作業するときの決まり」） |
| 保存して起動し直したら、AI 仲間の AllyComponent が消え、PlayerComponent と HitboxComponent が戻った（1-1b） | Player を複製した Entity が Prefab のインスタンスのままだった。インスタンスは読み込みのたびに Prefab の内容で作り直される（8章） | Prefab のインスタンスの Component を変える手順では、**保存の前に「リンクを解除」**（または「Prefab に反映」）を書く。確かめ方：Inspector に青い字の `Prefab：...` が出ていないこと |
| 「ROLE: …」が撃った直後しか出ない（1-3a） | 「`if (pc && ...) {` の行の**直前**に足す」と書いたが、`{` の**後ろ**（ブロックの中）に貼られた | `{` で終わる行の前後に足す指示では、**足した後の形（前後の行ごと）**を見せる。ファイルの変更が2か所以上なら全体で渡す |
| 渡したファイルの日本語（コメントと画面の文字）が全部壊れた（1-3b の `ViewportPanel.cpp`） | Shift-JIS のファイルを**メモ帳で開いて**中身をコピーした。今のメモ帳は BOM の無いファイルを UTF-8 として開くので、化けたまま貼られた | **手を入れたファイルは UTF-8（BOM 付き）で渡す**（3章）。メモ帳でも VS でも正しく開ける |

---

## 3. 環境・前提

- C++17 / DirectX 11 / Visual Studio 2022 (v143) / x64 / `Game.sln`・`Game.vcxproj`
- 外部ライブラリ（`External/`）：imgui-docking（**1.80 WIP**）、ImGuizmo、tinygltf、cereal、DirectXTex、Tracy
- **文字コードはファイルごとに違う。手を入れないファイルは、今の文字コードのまま保つ。**
  - **新しいファイルと、手を入れて渡すファイルは UTF-8（BOM 付き）・CRLF にする**（2026-11-10 にユーザーと決めた）。ユーザーは渡されたファイルをメモ帳で開いてコピーし、VS に貼ることがある。今のメモ帳は BOM の無いファイルを UTF-8 として開くので、Shift-JIS の日本語は壊れたまま貼られる（1-3b の `ViewportPanel.cpp` で起きた）。BOM 付きならメモ帳でも VS でも正しく開け、MSVC もそのままビルドできる（`u8"..."` も、普通の文字列も、今までと同じに動く）。
  - VS で新しく作って貼ったファイルは Shift-JIS で保存されることがある（`AllyComponent.*`、`Role.h` がそうなった）。次に手を入れるときに UTF-8 BOM にする。
  - ほとんどは **Shift-JIS（CP932）・CRLF**。ツールで読むと日本語コメントが文字化けして見えるが、壊れてはいない。
  - **UTF-8（BOM 付き）・CRLF** のもの：`Editor/` の `InspectorPanel.cpp` `EditorPanels.cpp` `AssetBrowserPanel.cpp` `ImGuiLayer.cpp` `AnimEditorPanels.cpp` `AnimGraphPanel.cpp` `AnimGraphCanvas.cpp` `AnimGraphStateMachineView.cpp` `AnimGraphPanelInternal.h`、`Serialization/StageSerializer.cpp`、`Animation/AnimBlendSpaceNode.*` `AnimationPose.h`、`Graphics/RenderTexture.h`。
  - 調べ方：先頭3バイトが `EF BB BF` なら UTF-8 BOM。貼り付けて保存するときに VS が「Unicode で保存しますか」と聞くことがある。
  - **`Shader/` の `.hlsl` / `.hlsli` だけは別の決まり：UTF-8（BOM なし）**。BOM 付きは fxc がエラーにし、Shift-JIS は日本語コメントで行が消えることがある（9章）。※ 今は VS で貼り付けた分が Shift-JIS のまま残っている（`Common.hlsli` など。行末が `\` になる行は無いので動いている）。直すときは 9章のコマンドで UTF-8 に変換する。
- 作業ディレクトリ（実行時のカレント）はプロジェクト直下。
  - アセットは `Data/` 以下（`kAssetRoot = "Data"`）。パスは `Data/Model/...` の形。
  - Scene の保存先は `Json/` 以下（`kSceneDir = "Json"`。パスは `SceneFilePath("Stage.json")` で作る）。
  - アニメーショングラフは `Data/Anim/<名前>.animgraph.json`。
- Debug の情報形式は `/Zi`（`/ZI` だと Tracy がエラーになる）。
- **フォント**（`ImGuiLayer.cpp` の `LoadUIFont`）：18px。`BIZ UDPゴシック` → `Meiryo UI` → `MS ゴシック` → `Data/Font/ArialUni.ttf` の順に探し、最初に見つかったものを使う。文字の範囲は ImGui の日本語（ひらがな・カタカナ・よく使う漢字）と記号（矢印・罫線・●★など）。範囲に無い漢字は「?」になる。**「狙」も範囲に無い**（2026-12-11 に実行中のフォントで確かめた。Inspector の Ally の「狙いのずれ」は「?いのずれ」と出ている。新しい文字では「撃つ」などに言い換える）。
- **FPS は 60 に固定**（`EngineConfig.h` の `kTargetFps`。`Engine.cpp` の `FrameLimiter`）。VSync はオフ（`Present(0, 0)`）。重さを測るときは `kTargetFps = 0`（制限なし）にして、**Release で、FPS ではなく ms で比べる**。Debug は ImGui の UI が重く出る（キャラを選ぶと Inspector と Anim Graph の分で約 0.2ms 増えるが、Release では差が無い）。

### ImGui 1.80 の注意
- `ImGui::SeparatorText` は無い → `Separator()` + `TextUnformatted()`
- `ImGuiViewport` は `GetWorkPos()` / `GetWorkSize()`
- キー入力は仮想キーコードで判定：`ImGui::IsKeyPressed('W')`、`0x71`(F2)、`0x0D`(Enter)、`' '`(Space)
- 大きい文字は `dl->AddText(font, size, ...)` と `font->CalcTextSizeA(...)`
- ビューポートへのドラッグ＆ドロップは「直前のUI部品＝描画画像」を受け取り先にしている。**画像とドロップ処理の間にボタンなどの部品を置かない**（線の描画だけなら可）。
- `ImDrawList::AddRect` の角の指定は `ImDrawCornerFlags_All`（新しい版の `ImDrawFlags` ではない）。

---

## 4. コードの構成

エンジンは `Source/Engine/`（名前空間 `uel`）。開始点（`wWinMain`）は `Source/Engine/Core/Main.cpp`。

**旧コードは削除済み**（コミット `8781c76`）。昔の実装（BehaviorTree、旧シェーダクラス、SphereCast など）を参考にしたいときは、削除直前のコミット `2df15d7` から読める：
```
git show 2df15d7:Source/AI/BehaviorTree.cpp
```
**シェーダは `Shader/`（プロジェクト直下）の `.hlsl` / `.hlsli`。** ビルド時に VS（FxCompile）が `Data/Shader/<名前>.cso` へコンパイルし、実行時に `ShaderLoader` が読む（9章。コミット `f5ac873` で C++ 内の文字列から移した）。昔の別実装の Toon / PBR（`8781c76` で一度消したもの）は `git show 8781c76:Shader/ToonPS.hlsl` のように読める。移行前の文字列版は `git show 53f5734:Source/Engine/Graphics/ShaderCommon.h`。

```
Shader/
  Common.hlsli         b0（ObjectCB）・t0/t1・s0/s1・PSIn・MakePSIn・MakeOutlinePSIn・PSOut（色＋法線の MRT）
  Lighting.hlsli       影（ShadowFactor）・Toon の段階・テクスチャの単純化・ShadeSurface（見た目の式はここ）
  SkyColor.hlsli       空のグラデーション SkyColor(dir)（画像が無いときの代わり）、空の回転 RotateSkyDir(dir, cs)、HDR → 画面の色 HdrToScreen(hdr, exposure)
  MeshVertex.hlsli     静的メッシュの VSIn と ToWorld
  SkinnedVertex.hlsli  スキンドの VSIn と ToWorld（Skin を呼ぶ）
  Skinning.hlsli       b1（Bones[128]）と Skin()（本描画と影で共用）
  Shadow.hlsli         影パスの b0（ShadowCB）
  Skybox.hlsli / PostProcess.hlsli   それぞれの cbuffer と VS→PS の構造体
  MeshVS / MeshOutlineVS / SkinnedMeshVS / SkinnedMeshOutlineVS / ShadowVS / ShadowSkinnedVS /
  SkyboxVS / PostProcessVS  (.hlsl, 頂点)
  SurfacePS / OutlinePS / SkyboxPS / PostProcessPS  (.hlsl, ピクセル)
```

```
Source/Engine/
  Core/          Main（wWinMain）, Engine（メインループ、Scene管理、Play開始/停止/Scene遷移、FPS固定）
  Platform/      Window
  Config/        EngineConfig（kAssetRoot, kSceneDir, SceneFilePath, kTargetFps, kMaxDeltaTime, ClampDeltaTime）
  Components/    Component（基底）と、すべての Component（フォルダの中は分けない）
                 Transform / MeshRenderer / SkinnedMesh / Animator / Shader / HP / Player / Ally / Opponent /
                 Hitbox / NavObstacle / Spawner / GameRule / ScreenUI / PrefabInstance /
                 Role（ロールの親）/ Tank / DPS / Support / PartySetup / LifeState（ダウン・蘇生）/
                 Guide（案内ロボット）/ GuidePoint（道の経由点。ヘッダだけ）/ Boss（ボスの目印。ヘッダだけ） / NavBounds（経路探索の範囲。ヘッダだけ）/
                 AIPerception（AI の目と耳。見る・聞く・攻撃された。持ち主の Ally が Tick を呼ぶ。AI-8a〜8d）
  Scene/         EntityId, Entity, World
  Game/          GameContext, InputState, GameFlow（Component が使う、ゲーム側の受け渡し用の型）,
                 Team（陣営。ヘッダだけ）, Role（ロール。ヘッダだけ）, WeaponTrace（弾の線とダメージ、壁でさえぎられているか。プレイヤーと AI 仲間で共用）,
                 Weapon（武器の値の表・状態・撃つ／リロードの共通の関数。3-3）, NavBake（Scene から経路探索のグリッドを作る。5-4c）,
                 MatchStats（チームの成績。ヘッダだけ。5-5b）
  Animation/     Skeleton, AnimationClip, SkinnedModel, AnimationPose（ポーズの計算・ブレンド）,
                 AnimParams, AnimNode（基底・AnimNodePtr・AnimClipNode）, AnimBlendSpaceNode,
                 AnimStateMachineNode, AnimLayeredBlendNode（骨ごとに2つの姿勢を混ぜる）,
                 AnimMontage, AnimAimOffset（視点の角度で背骨を曲げる）
  Systems/       RenderSystem（描画）, AnimationSystem（毎フレームの姿勢の計算）
  Graphics/      GraphicsDevice, RenderTexture（シーン用／色だけ の2種類）, Mesh,
                 MeshShader, SkinnedMeshShader, SkinnedRenderModel,
                 ShaderCommon（b0 の C++ 側の形 ObjectCB と FillShading）, ShaderLoader（.cso の読み込み）,
                 ShadingParams（描き方のデータ）,
                 EngineSkybox, EngineShadowMap, SceneLighting, PostProcess, PostProcessSettings,
                 DdsTexture（DDS の読み込み。自作）, EnvironmentMap（空・映り込み用のキューブマップと LUT。Data/Sprite/IBL_PureSky）,
                 ShaderHotReload（実行中に .hlsl を保存するとコンパイルし直す。作業中：コミット済みだが、2026-11-09 時点では Engine からまだ呼ばれていない）
  Assets/        GltfMeshLoader, MeshCache, GltfSkinnedLoader, SkinnedModelCache,
                 TinyGltfImpl（tinygltf / stb_image の実装の埋め込み。プロジェクトで1か所だけ）
  AI/            EngineNavGrid（A*。5-4c から地面を見て作れる。地面の調べ方は関数で受け取る）,
                 Blackboard（AI の判断の情報。キーは番号で引く。AI-1）, BehaviorTree（BT の木と動いている状態。AI-2）,
                 BTNodes（Selector・Sequence・SimpleParallel・Blackboard の Decorator・Wait。AI-2）, AllyBehavior（AI 仲間の木。AI-2）, AllyServices（AI 仲間の Service：相手を選ぶ。AI-3）, AllyQueries（AI 仲間が周りを調べる関数。AI-3）, AllyTasks（AI 仲間の Task：起こしに行く・ついて行く。AI-4）, AllyHandTasks（AI 仲間の手の Task：起こす・回復・撃つ と、毎フレームの WeaponUpkeep。AI-5）, BTNodeRegistry（ノードの種類の名前から作る表。AI-6）, AIStimulus（音・攻撃の出来事を AI に伝える輪のバッファ。UE の ReportNoiseEvent / ReportDamageEvent。AI-8b）, UtilityAI（Utility AI：点数のカーブ・掛け算＋補正、BT のノード UtilitySelector と Decorator UtilityScore。AI-9a）
  Physics/       GroundQuery（メッシュへのレイ。中身は MeshBVH で調べる）, MeshBVH（三角形の箱の木。5-4a）, HitShapes（球・カプセルへのレイ）
  Serialization/ StageSerializer（Scene・Scene一覧・Prefab・Environment）, AnimGraphSerializer（アニメーショングラフ）, BehaviorTreeSerializer（Behavior Tree。AI-6）
  Editor/        ImGuiLayer（フォント・ドッキング）, ViewportPanel, EditorCamera,
                 EditorPanels（Hierarchy・メニューバー・ショートカット・Environment・NavGrid）,
                 InspectorPanel, AssetBrowserPanel, GuideOverlay（案内ロボットの道の線と HUD。5-1）,
                 WaveOverlay（ウェーブの表示とボスの HP バー。5-3）, ScreenOverlay（Title・ロール選択・Result の画面。5-5a）, AIDebugOverlay（F3 の AI 表示。Blackboard と BT・Perception。AI-1・AI-2・AI-8a）, AIPerceptionInspector（Inspector の AIPerception の欄の中身。AI-8d）, NodeCanvas（ノードエディタの共通のキャンバス。AI-7a）, BehaviorTreeEditor（「Behavior Tree」ウィンドウ。AI-7a）, BTEditorDocument（BT エディタで開いているファイル：保存・元に戻す・ノードとキーを直す操作。ImGui を使わない。AI-7b-1・AI-7b-2）, BTEditorDetails（BT エディタの右の欄。AI-7b-2）, BehaviorTreeEditorInternal.h（BT エディタの2ファイルで共有する状態。namespace uel::bteditor）,
                 AnimEditorPanels（Animation パネル、ノードの詳細欄、通知の編集欄）,
                 AnimGraphPanel（Anim Graph パネルの入口・パラメータ・モンタージュ）,
                 AnimGraphCanvas（キャンバスの共通処理とポーズグラフ）, AnimGraphStateMachineView（ステートマシンの画面）,
                 AnimGraphPanelInternal.h（Anim Graph の3ファイルで共有する定数と状態。namespace uel::animgraph）,
                 CommandHistory, EntityCommands, TransformEdit
```
- `EditorPanels.h` に、Editor の各パネルの関数（`DrawInspectorPanel` など）の宣言がまとまっている。`AnimGraphPanel.h` だけは別。
- Anim Graph の3ファイルは、パネルの状態を `uel::animgraph::g`（`PanelState`。実体は `AnimGraphCanvas.cpp`）で共有している。
- `Source/` 直下の `export_to_text.bat`・`structure.txt`・`ファイル階層構造テキスト出力ツール.bat` は、ユーザーの道具（ビルドとは関係ない）。

### 基本の考え方
- **Entity + Component。** `Component` は `virtual void Update(GameContext&)` と、純粋仮想の `Clone()` を持つ。
  描画・姿勢の計算・保存などはエンジン側（System / Serializer）が担当し、ゲームの動きは Component の `Update` に書く（UE寄りのハイブリッド）。
- **`EntityId` は index + generation。** 消したEntityの古いIDは無効になる。
- **編集用World と Play用World は別。** Play 開始時に `World::Clone()` で複製し、`playWorld` を動かす。Stop すれば編集内容は無傷。
  → **Play中に Inspector で変えた値は、実行中のWorldには反映されない**（次の Play から）。Anim Graph パネルは Play 中は実行中の World を表示するが、そこでの編集は残らない。
- Play 開始時、プレイヤーの `MeshRenderer` / `SkinnedMesh` の `firstPerson` を true にする（一人称表示）。

### 1フレームの流れ（`Engine::Run`）
1. タイトルバーの FPS 表示（0.5秒ごと）、メニューバー（保存・Play切替・Scene切替／追加／リネーム）
2. Play中なら、前フレームに出された Scene遷移リクエストを処理（`LoadPlayScene`）
3. `ViewportPanel::DrawUI`：（Play中）NavGrid を bake → 全 Component の `Update`（`dt` は `ClampDeltaTime` で上限付き）→ `FlushDestroy` → カメラ決定 → 画像表示 → オーバーレイ
4. 各パネル（Hierarchy / Inspector / Asset Browser / Environment / Animation / Anim Graph / NavGrid）。Environment はライト（`SceneLighting`）とポストプロセス（`PostProcessSettings`）の両方を編集する。どちらも `Engine` が1つずつ持つ
5. Prefab の Apply があれば全Sceneへ反映
6. `AnimationSystem::Update`：スキンドの全 Entity の姿勢を計算する（編集中も Play 中も動く。`dt` は上限付き）
7. `ViewportPanel::RenderScene`：**シャドウパス（静的 → スキンド）→ 空 → 静的メッシュ → スキンドメッシュ → ポストプロセス**（詳しくは9章「描画の流れ」）
8. ImGui の描画、`Present`、`FrameLimiter::Wait`（次のフレームの時刻まで待つ）

※ 3 の「画像表示」は 7 より先に呼ばれるが、ImGui が実際に描くのはフレームの最後なので、その時点の画像が出る。**表示用テクスチャの作り直し（リサイズ）は `DrawUI` の中だけで行う**（`RenderScene` で作り直すと、ImGui に渡したポインタが無効になる）。
※ Component の `Update`（3）は姿勢の計算（6）より先。だから **アニメの通知（Notify）をゲーム側が受け取るのは次のフレーム**になる。

### Play中の更新ループの決まり
- **添字で回している**（`for (size_t i = 0; i < world.Slots().size(); ++i)`）。Spawner が途中で Entity を増やしても壊れないようにするため。範囲for に戻さない。
- Component の `Update` の中で **自分自身の Entity を消すときは `world.DestroyLater(id)`**（全員の `Update` の後に `FlushDestroy` でまとめて消す）。`DestroyEntity` を直接呼ばない。
- `GameContext` の中身：`world, self, meshCache, device, dt, input, nav, flow`
- 入力（`InputState`）はフレームごと：`jumpPressed`・`shootClicked` は押した1フレームだけ true。

---

## 5. Component 一覧

| Component | 役割 | 主な項目 |
|---|---|---|
| Transform | 位置・回転（度）・スケール | `position, rotationEuler, scale` |
| MeshRenderer | 静的メッシュの描画。壁・床・地面の判定にも使う | `assetId, color, visible, hiddenSubmesh, submeshRole, firstPerson, noCollisionSubmesh`（当たり判定なし。版 27。5-4b） |
| SkinnedMesh | スキン付きメッシュ（どのモデルか）と「いまの姿勢」。姿勢は AnimationSystem が書く | `assetPath, animPath`（追加のアニメ GLB。複数可）, `clipIndex, time, speed, playing, loop, visible, color, fpHideBone`（一人称で潰す骨）。実行時：`firstPerson, boneGlobal, palette` |
| Animator | アニメの制御（UE の AnimInstance）。グラフが空ならクリップ1つをクロスフェード再生、グラフがあればグラフが姿勢を決める（6章） | `clipIndex, speed, loop, playing, blendTime, params, graph, graphPath, montages`。`Play()`, `PlayMontage("名前")`, `StopMontage()`, `WasFired("通知名")` |
| Shader | その Entity の MeshRenderer / SkinnedMesh を**どう描くか**。付けていなければ既定（Lit）。中身は `ShadingParams` 1つ | `mode`(Lit / Unlit / Toon), `receiveShadow`, `metallic`, `roughness`, `specularStrength`, `rim*`, `toon*`（しきい値・ぼかし・陰の色・テクスチャの単純化）, `outline*`（背面法の輪郭線） |
| HP | 体力 | `hp, maxHp` |
| Player | 操作キャラ。**これを持つEntityがプレイヤー**（AI 仲間には付けない。0章） | `moveSpeed, eyeHeight, eyeForward, groundY, radius`。アニメへ `Speed / MoveX / MoveY / Grounded / Jump / Attack / Dead / AimPitch / Heal / Downed / Revive` を渡す。武器（3-3）・Support の回復（3-2）・E で起こす（4-2）。HUD 用に `GetAmmo / GetMagazineSize / GetReloadProgress`、`IsHealing / GetHealTo`、`CanRevive / IsReviving / GetReviveProgress` |
| Ally | AI 仲間の「頭」（UE の AIController。全ロール共通の判断）。**判断は Behavior Tree**（`AI/AllyBehavior` の木。Service が相手を選び、Task が動く・起こす・回復する・撃つ。2026-11-30 の AI-1〜AI-5 で移した。12章）。追従：PlayerComponent を持つ Entity を A* の経路で追い、`followDistance` まで近づいたら止まる。`resumeDistance` より離れたら動き出す（ヒステリシス）。経路は `repathInterval` ごと、しかも相手が 0.5m 以上動いたときだけ計算し直す。地面の判定は動いたとき・空中にいるときだけ（1-1）。HP 0 で戦闘不能（止まる。`IsIncapacitated()`。1-2c）。攻撃：射程の中のいちばん近い見える敵を、ロールの武器で撃つ（2-2a・3-5）。Support なら回復（2-3）。ダウンした味方を予約して起こしに行く（4-3）。止まっている間は 起こす相手 → 回復の相手 → 敵 → プレイヤー の順に向く（0章） | `moveSpeed, followDistance, resumeDistance, repathInterval`（4つとも保存する）。攻撃の `attackRange, attackInterval`（AI の撃つ間隔の下限）`, aimSpread`（AI の狙いのずれ）`, aimHeight, searchInterval, reactionTime`（保存する。版 23。Inspector の「攻撃」欄。`attackDamage` は 3-5 で消した）。判断の木の `behaviorTree`（既定 `Ally`）と `roleTrees[3]`（ロールごと。空なら既定。保存する。版 30。ロールは PartySetup が `AssignRole` で渡す。AI-7c）。`usePerception`（知った敵だけ撃つ。既定 true。保存する。版 31。AI-8c・8d）。アニメへ `Speed / Dead / Attack / Heal / Revive / Downed` を渡す（Bool は変わったときだけ書く）。HUD 用に `GetTarget()`、最後の弾の線 `GetShotFrom/To/Time()`、`GetAmmo / GetMagazineSize / IsReloading`、`GetReviveTarget / IsReviving` |
| AIPerception | AI の目と耳（AI-8a〜8d。UE の AIPerceptionComponent）。自分の Update は持たず、持ち主の AllyComponent が木より先に `Tick` を呼ぶ（無ければ Play の始めに Ally が付ける）。見る（距離・視野の角度・近くで気づく距離。線は間隔ごと・本数の上限つき）、聞く（`AI/AIStimulus` の銃声）、攻撃された。知っている相手の一覧 `Known()`（見えている・覚えているだけ、知った感覚、最後に知った位置）。AI 仲間は知っている敵だけを撃つ（`AllyComponent::usePerception`） | `sightRadius, loseSightRadius, peripheralAngle, nearRadius, maxAge, updateInterval, maxTracesPerUpdate, hearingRange, useHearing, useDamage`（保存する。版 31。Inspector の欄は `Editor/AIPerceptionInspector`） |
| Role / Tank / DPS / Support | ロール（「何ができるか」。UE の GAS の Ability）。`RoleComponent::GetRole()`、`GetWeapon()`（`Game/Weapon` の表から）、`weaponState`（弾の残りなど。3-3）。Support だけ回復の値を持つ（2-3a）。アビリティは段階 6。保存しない（PartySetup が付ける） | Support：`healPerSecond, healRange, healStartRatio, healStopRatio` |
| LifeState | ダウン・蘇生（段階 4。0章「ダウン・蘇生」）。Alive → Downed → Dead。Alive 以外の間は HP を 0 に保つ。保存しない（PartySetup が3人に付ける） | `downDuration`（30）`, reviveTime`（3）`, reviveHpRatio`（0.5）。`AddReviveProgress, GetReviveProgress, IsBeingRevived, GetReviver, ReserveRevive, IsTakenByOther, GetDownTimeLeft` |
| PartySetup | Stage の開始時に3人をそろえる（UE の GameMode）。0章「3人の配置」 | `allyPrefab, spawnBack, spawnSide`（保存する）。`HasError()` |
| Guide | 案内ロボット（段階 5。0章「ウェーブの進め方」）。経由点を `order` の順にまっすぐ進み、止まる場所で F の合図を待つ | `moveSpeed, signalRange, markerHeight`（保存する。版 24）。`GetState, CanSignal, GetStopsReached, GetStopCount, HasError, IsFighting, ClearBannerTime`（5-2）。アニメへ `Speed / Waiting` |
| GuidePoint | 案内ロボットの道の経由点（ヘッダだけ。Update なし） | `order, stopHere`（保存する。版 24） |
| Opponent | 敵。NavGrid の経路で、HP の残っている敵対陣営（プレイヤー・AI 仲間）のいちばん近い相手を追い、近づいたら攻撃（1-2b）。HP 0 で倒れてから消える。撃たれるとモンタージュ `HitReact` でひるむ（定義が無ければひるまない） | `moveSpeed, stopRange`（保存する）、`attackRange, attackDamage, attackInterval`（保存する。版 26）、`attackHitDelay, attackMoveLock, deathDelay`（保存しない）。アニメへ `Speed / Attack / Dead` を渡し、通知 `Hit` でダメージ |
| Boss | ボスの目印（5-3）。HUD が画面の上に HP バーを出す。HPComponent と OpponentComponent も要る | `displayName`（保存する。版 26） |
| Hitbox | 当たり判定（胴体カプセル＋頭の球） | `bodyBottom, bodyTop, bodyRadius, headHeight, headRadius, headMultiplier` |
| NavObstacle | NavGrid を塞ぐ箱 | `halfX, halfZ` |
| NavBounds | 経路探索のグリッドを作る範囲（5-4c。UE の NavMeshBoundsVolume）。Play の始めに、箱の中で地面を見てグリッドを作る | `halfX, halfY, halfZ, cellSize, maxStep`（保存する。版 28） |
| Spawner | Prefab から敵をウェーブで湧かせる。`activateAtStop` が 1 以上なら、案内ロボットがその止まる場所に着いたら始まる（5-2） | `prefabPath, waveCount, baseCount, countIncrease, spawnInterval, firstDelay, waveDelay, spawnRadius, activateAtStop`（版 25）。`IsFinished, IsDormant, HasError, ErrorText, CurrentWave, BannerTime` |
| GameRule | 勝敗判定 → Scene遷移 | `winScene, loseScene, endDelay` |
| ScreenUI | Title / Result / ロール選択の画面 | `title, subtitle, buttonText, nextScene, showResult, roleSelect`（オンで3つのロールのボタン。1-3b）、`button2Text, button2Scene, button3Text, button3Scene`（2・3 つ目のボタン。版 29。5-5c） |
| PrefabInstance | どの Prefab から作ったか | `path` |
| WeaponModel | 手に持つ武器を骨に付けて見せる（見た目だけ。見た目-1。0章「見た目」）。SkinnedMesh と同じ Entity に付ける。描くのは `RenderSystem::RenderWeapons` | `meshPath, boneName, offsetPos, offsetRot, scale, fpPos, fpRot, visible`（保存する。版 32） |

### 今のゲームの仕様（実装済みの部分。新しい方針は0章）
今の実装は「1人のプレイヤーが、1種類の敵のウェーブを倒す」形。0章の協力型 PvE へ、ロードマップに沿って作り変えていく。
- 操作：Viewport をクリックしてマウスを固定（Esc で離す）、マウスで視点、WASD 移動、Space ジャンプ、左クリック（押している間）で射撃、R でリロード、右クリックで回復（Support）、E 長押しでダウンした味方を起こす、F で案内ロボットに合図（5-1）
- 射撃：ダメージ・連射・装弾数はロールの武器（0章「武器」。今は3ロールとも 34 ダメージの仮の値）。ヒットボックスの頭は倍率（既定2倍）。壁の向こうには当たらない。ヒットボックスが無くHPを持つ物はメッシュで判定。倒れている最中の敵には当たらない。
- 敵：0.25秒ごとに A* で経路を再計算。攻撃は `attackInterval` ごと。ダメージは、グラフに通知 `Hit` があればその瞬間、無ければ `attackHitDelay` 秒後。HP が 0 になったら `Dead` を立て、`deathDelay` 秒後に `DestroyLater`。
- NavGrid（Play中）：Play の始め・Scene が変わったときに1回だけ作る。NavBounds があればその箱の範囲で地面を見て作る（海・崖・木・岩を自動で塞ぐ）。無ければ中心 (0,0,0)、セル 1m、60×60 で、塞ぐのは NavObstacle だけ（5-4c）。
- 流れ：Title →(START)→ RoleSelect →(ロールを選ぶ)→ Stage →(全ウェーブ撃破 or 死亡)→ Result →（もう一度 → Stage ／ ロール選択 → RoleSelect ／ タイトル → Title）
- HUD（ImGui。`ViewportPanel` のオーバーレイ）：照準、ヒットマーカー、左上に「ROLE: …」、左下にプレイヤーの HP、その上に AI 仲間の HP（緑。名前と数値）、上の中央にウェーブとボスの HP バー（5-3。`WaveOverlay.cpp`）、AI 仲間の頭の上に名札、AI 仲間が撃った直後の弾の線（黒い縁＋明るい線。0.08 秒。2-2b）、Support の回復の線（黒い縁＋脈打つ緑。回復している間ずっと。自分を回復しているときは胸に緑の輪。プレイヤーが回復されているときは HP バーの右に「+ HEAL」。2-3b）、右下に弾数（3-3）、AI 仲間の HP の横に弾数・DOWNED・REVIVING・DEAD、ダウンの表示と印（段階 4。0章「ダウン・蘇生」）、案内ロボットの印と「F：ロボットを進める」（5-1。`GuideOverlay.cpp`）。3D の点・線は `project`（点）と `projectSegment`（線。カメラの near の面で切ってから写すので、端がカメラの後ろでも描ける）で画面に写す。ImGui で上に描くので、壁に隠れない。明るい背景でも読めるよう、文字に黒い影を付けている（`shadowText`）
  - クリア条件：全 Spawner が最終ウェーブまで終了、かつ敵が0体（眠っている Spawner は終わっていない扱い。5-2）。HP の無い敵は倒せないので、クリアできなくなる
  - Scene遷移は `GameFlow::requestedScene` に名前を入れる（次のフレームの頭で切り替わる）
- 当たり判定に使う地面・壁は「Visible な MeshRenderer」。「当たり判定なし」のサブメッシュは除く（5-4b）。スキンドのキャラは MeshRenderer を非表示にして使う。
- 一人称：プレイヤーの `SkinnedMesh::fpHideBone`（頭など）のスケールをほぼ 0 にして、カメラの前に自分の頭が映らないようにする。

---

## 6. アニメーション

### 全体の形
- **`AnimatorComponent` が「状態と指示」、`AnimationSystem` が「計算」、`SkinnedMeshComponent` が「結果（`boneGlobal` / `palette`）」を持つ。** 描画（RenderSystem）は `palette` を読むだけ（影と本描画で同じものを使う）。
- `AnimationSystem::Update` の中の順番（Entity ごと）：
  1. ローカル姿勢を決める：Animator（グラフあり）→ Animator（クリップ1つ・クロスフェード）→ SkinnedMesh（クリップ1つ）の順に、あるものを使う
  2. モンタージュを上に重ねる（再生中だけ）
  3. エイムオフセットで背骨を曲げる（`an->aim.enabled` のときだけ）
  4. 一人称なら `fpHideBone` を潰す
  5. 通知の記録（`events`、表示用の `lastEvent`）
  6. 行列にして `boneGlobal` / `palette` へ
- Trigger パラメータは、グラフの計算が終わったら毎フレーム 0 に戻す（1フレームだけ有効）。

### グラフ（ノードの木）
- ノードの基底は `AnimNode`（`Update` で時間を進め、`Evaluate` で姿勢を出す。`Clone` で子ごと複製）。ノードの持ち主は `AnimNodePtr`（コピーすると中身を Clone する。だから Animator の `Clone()` は普通のコピーで済む）。
- ノードの種類（`TypeName()` の文字列は保存にも使う。変えない）
  - **Clip**（`AnimClipNode`）：クリップを**名前で**指定して再生。`loop`、`speed`、`speedParam`（Float パラメータを速度に掛ける）、`notifies`（時刻と名前）
  - **BlendSpace1D**（`AnimBlendSpace1DNode`）：Float パラメータ1つを軸に、近い2つのクリップを混ぜる。2つは**同じ割合の位置（位相）**で再生する（歩きと走りの足がずれない）。`smoothTime` で入力をなめらかに追う
  - **StateMachine**（`AnimStateMachineNode`）：状態（中身は Clip か BlendSpace1D）と遷移。遷移は**上から順に調べて最初に成り立ったもの**を使う。条件はすべて成り立ったとき（Float は `> / <`、Bool は true / false、Trigger は立っていれば）。`from = -1` は「Any（どの状態からでも）」。`waitForEnd` は「移る前の状態のクリップが終わってから」（ループしないクリップのときだけ効く）
  - **LayeredBlend**（`AnimLayeredBlendNode`。UE の Layered blend per bone）：`basePose`（全身。移動のステートマシンなど）の上に、`blendPose`（構え・攻撃など）を `maskBone`（例：`"spine"`）から先の骨にだけ重ねる。`maskBone` が空なら全身。`weight` と `weightParam`（Float パラメータを掛ける）、境目を何段の骨でなじませるかの `maskBlendDepth`。重みが 0 のときも両方の時間を進める
    - **置けるのは根だけ**（エディタの制限）。2つの入力に置けるのは Clip / BlendSpace1D / StateMachine。
    - 通知は両方の入力から出る。`HasNotify` は子まで探す（だから `OpponentComponent` の「グラフに `Hit` があるか」は入力の中まで見る）。
    - 「再生が終わったか」（`IsFinished`）は下地（`basePose`）で判断する。
    - マスクは骨の名前・段数・骨格が変わったときだけ作り直す（毎フレームは作らない）。
- 状態の中身にステートマシンは入れられない（入れ子なし）。
- **エイムオフセット**（`AnimAimOffset`。`AnimatorComponent::aim`。UE の Aim Offset）：**ノードではなく、グラフのアセットに一緒に保存する設定**（UE ではノードだが、根に箱を置くとエディタで中のステートマシンを開けなくなるため、こうした）。視点の上下・左右の角度のパラメータ（`pitchParam` 既定 `"AimPitch"`、`yawParam`。度）に合わせて、`startBone` から `endBone` までの背骨を少しずつ曲げる。上下を向いたクリップは要らない（骨を回して作る手続き型）。`maxPitch` / `maxYaw`（既定 60 度）で制限、`invertPitch` / `invertYaw` で向きを反転。グラフとモンタージュの後にかける。プレイヤーは `AimPitch` を渡している（グラフにそのパラメータとエイムの設定が無ければ何も起きない）。
  - `enabled` の既定は false（使うときに Anim Graph の「エイム」の欄でオンにする）。
  - 回す軸は**モデルの空間**（上下は X 軸、左右は Y 軸）。骨ごとのローカルの軸の向きがばらばらなモデルでも同じ向きに曲がる。左手系なので、上を + にするため X 軸まわりは符号を逆にしている。
  - 角度は曲げる骨の本数で等分して、根元の骨から順に足していく（腰から急に折れず、背中全体で反る）。
- `CondOp` と `AnimParamType` は数値で保存している。**並び順を変えない**（増やすときは末尾）。

### パラメータ・通知・モンタージュ
- **ゲーム側はクリップを知らない。** パラメータに値を書くだけで、どのクリップを出すかはグラフが決める。
  - 書くときは `params.SetIfExists("Speed", v)`（グラフにその名前が無ければ何もしない。勝手に増やさないため）。
  - 名前は Component の定数で持つ（`PlayerComponent::kAnimSpeed` など）。Player と Opponent で `Speed / Attack / Dead` は同じ名前。
- **通知（Notify）**：Clip ノード（とモンタージュ）の時刻に名前を置くと、再生位置がそこを通ったフレームに `events` に入る。ゲーム側は**次のフレームに** `an->WasFired("Hit")` で受け取る。
- **モンタージュ**：グラフの上に1回だけ重ねて再生するクリップ（UE の Anim Montage）。定義（名前・クリップ・`blendIn`・`blendOut`・`rate`・通知、重ねる範囲の `maskBone` / `maskBlendDepth`）はグラフのアセットに保存する。`maskBone` が空なら全身、骨の名前なら上半身などだけに重ねる。ゲーム側は `PlayMontage("HitReact")` と名前で呼ぶ。下のグラフは止めずに進むので、抜けると「今の」動きに戻る。再生中に別のモンタージュを呼ぶと、今の姿勢から混ぜて切り替える。同時に再生できるのは1つ。

### グラフのアセット（`AnimGraphSerializer`）
- `Data/Anim/<名前>.animgraph.json`。中身：パラメータの一覧（今の値が初期値。Trigger は 0 で保存）、ノードの木、モンタージュの定義、エイムオフセットの設定。
- 版は `kAnimGraphVersion = 7`（1 最初 / 2 エディタ上の位置 / 3 通知 / 4 モンタージュ / 5 モンタージュの重ねる範囲 / 6 LayeredBlend / 7 エイムオフセット）。Scene と同じく「その版以降だけ読む」。
- Scene に保存するのは `graphPath` だけ（`anGraph`）。読み込み時にグラフのファイルを読む。**グラフの変更は「保存」ボタンを押すまでファイルに残らない。**
- 名前だけ（`Enemy`）を入れると `AnimGraphPathFromName` が `Data/Anim/Enemy.animgraph.json` にする。
- 今あるグラフ（2026-11-09 時点）：
  - `Enemy`：版 7。根が LayeredBlend（下地＝Idle / Run / Death のステートマシン、重ねる側＝Guard / Attack / Death のステートマシン、`spine` から先）。エイムを使っている。モンタージュ `HitReact`
  - `Players`：版 6。根が LayeredBlend（入力は2つともステートマシン）。エイムは無し
  - `Character` / `Large` / `Player1`：版 2。根がステートマシンだけ

### エディタ
- **Inspector の Animator 欄**：クリップ1つの再生、グラフのファイルの保存／読み込み、グラフの根が Clip / BlendSpace1D / LayeredBlend ならその詳細（LayeredBlend は入力の中身も入れ子で出る）、パラメータの編集。
- **Anim Graph パネル**：上にファイルの行、左にパラメータ・モンタージュ・エイム、中央にキャンバス、右に選んだものの詳細。
  - ポーズグラフ（根のノード → 出力ポーズ）。右クリックでノードの追加・置き換え・削除。StateMachine はダブルクリックで中へ。
  - 右クリックの「Layered Blend（上半身に重ねる）」で根を置き換えると、**今までの根のノードが自動で下地に入る**（重ねる範囲は、名前に `spine` を含む最初の骨が初期値）。
  - 根が LayeredBlend のときは、左に入力の箱が2つ（下地・重ねる側）出る。箱をクリックで右に中身、右クリックで入力の置き換え・削除、StateMachine ならダブルクリックで開く（上の行は `AnimGraph > 下地の State Machine` のように出る。開いているのがどれかは `g.smSlot`：0 = 根、1 = 下地、2 = 重ねる側）。
  - 「全体を表示（F）」は、箱全体が入る大きさ（最大 100%）に合わせる。別のグラフを開いたときも自動で合わせる。
  - 左の欄の「エイム」：使う／使わない、曲げ始め・曲げ終わりの骨、上下・左右のパラメータ（無ければ「作る」ボタン）、最大の角度、反転。曲げる骨の本数と今の角度も出る。
  - ステートマシンの画面：右クリックで状態の追加・遷移の追加、ドラッグで移動、ホイールで拡大縮小、F で全体表示。
- **Animation パネル**：クリップの一覧とタイムライン（グラフを使っていない Entity のとき）。
- Asset Browser のグラフ（`[グラフ]`）は、Inspector や Anim Graph のファイル欄へドラッグ＆ドロップで読み込める（種類 `ASSET_ANIMGRAPH`）。

---

## 7. 新しい Component を足すときのチェックリスト

1. **ファイル名の重複を確認**（`Source/` 全体を検索）
2. `Source/Engine/Components/` にヘッダを作る：`Component` を継承し、`Clone()` を実装（`return std::make_unique<T>(*this);`）。動きが必要なら `Update(GameContext&)`
3. ユーザーが **.sln に追加**（`.cpp` があればそれも）
4. `Editor/InspectorPanel.cpp`
   - include を追加
   - 編集UIのブロック（`PushID` / `bool removeIt = false; const bool open = ComponentHeader(u8"見出し", &removeIt);` / `if (removeIt) e->RemoveComponent<T>(); else if (open) { 各項目 }` / `PopID`。見出しは折りたためる。2026-11-20 から）を、**一番下の「+ コンポーネントを追加」より前（今は ScreenUI のブロックの後ろ）**に足す。`ImGui::End();` の直前ではない。
   - 「+ コンポーネントを追加」のポップアップの中（`BeginPopup` 〜 `EndPopup` の間）に `MenuItem` を1行。並びは編集UIと同じ順（見た目・アニメ → 区切り線 → ゲーム）。
   - 文字列の編集には `editStr` ラムダを使える（見出し「コンポーネント」の直後で定義している）。
   - 表示する文字は `u8"..."` で日本語に（2章）。
5. `Serialization/StageSerializer.cpp`（保存したい場合）
   - include を追加
   - `kSchemaLatest` を +1
   - `EntityDTO` にメンバを追加し、`serialize` に `if (g_loadSchema >= N) ar(...);` を追加
   - `ToDTO` と `FromDTO` に追加（`PrefabInstanceComponent` の行より前。※ Animator だけ今その後ろにあるが、PrefabInstance は `Update` を持たないので動作は同じ）
6. Prefab のインスタンスに付けた場合は **Prefab に反映** で全体に反映

※ Delete→Undo と Duplicate は `Clone()` で全 Component を複製するので、追加の作業は不要。

---

## 8. 保存形式

- Scene：`Json/<Scene名>.json`。一覧は `Json/Scenes.json`。起動時は `Scenes.json` の一覧で読み込み、無いときだけデモの2Sceneを作る。`Json/` フォルダが無ければ起動時に作る。
- Environment（ライトとポストプロセスの設定）：`Json/Environment.json`。**Scene を保存（Ctrl+S）したときに一緒に保存**し、起動時に読む。版は `kEnvSchemaLatest = 2`（1 最初 / 2 空の明るさ `skyExposure` と回転 `skyRotation`）。Scene と同じく「その版以降だけ読む」ので、版 1 のファイルは空の2つが既定値（1 / 0）になる。確認用の表示モード（`debugView`）だけは保存しない。
- Prefab：`Data/Prefabs/<名前>.prefab.json`（Entity 1個ぶん。位置は 0 で保存）
- アニメーショングラフ：`Data/Anim/<名前>.animgraph.json`（6章）
- Behavior Tree：`Data/AI/<名前>.bt.json`（12章。AI-6）。今あるのは `Ally.bt.json`（AI 仲間の木）。形の版は `kBehaviorTreeFileVersion = 2`（`Serialization/BehaviorTreeSerializer.cpp`。1 最初 / 2 ノードのエディタ上の箱の位置 `x` `y`。AI-7b-1）。rapidjson で直接読み書きする（ノードの種類ごとに設定値が違うため）。種類・列挙・キーは名前で書く
- **Scene の schemaVersion は現在 32。** ファイルの版に存在する項目だけを読む方式なので、古いファイルもそのまま読める。

| 版 | 追加した項目 |
|---|---|
| 3 | Transform / Mesh / HP / Opponent / Player |
| 4 | SkinnedMesh |
| 5 | SkinnedMesh の animPath |
| 6 | NavObstacle |
| 7 | ScreenUI / GameRule |
| 8 | prefabPath（Prefab とのリンク） |
| 9 | Hitbox |
| 10 | Spawner |
| 11 | Shader（mode, receiveShadow） |
| 12 | Shader のスペキュラ・リム（`shSpecPower` は 12〜15 だけに存在） |
| 13 | Shader の Toon（しきい値・ぼかし・陰の色） |
| 14 | Shader のアウトライン（太さ・色） |
| 15 | Shader の Toon テクスチャ単純化（steps, smooth） |
| 16 | Shader の metallic / roughness（`shSpecPower` を廃止して `shRoughness` に置き換え） |
| 17 | Animator（clip, speed, loop, blendTime） |
| 18 | Animator のグラフのパス（`anGraph`） |
| 19 | SkinnedMesh の `fpHideBone`（`skFpHide`） |
| 20 | Ally（`hasAlly, alMoveSpeed, alFollowDist, alResumeDist, alRepath`） |
| 21 | ScreenUI の `roleSelect`（`uiRoleSelect`） |
| 22 | PartySetup（`hasParty, ptPrefab, ptBack, ptSide`） |
| 23 | Ally の攻撃（`alAtkRange, alAtkDamage, alAtkInterval, alAimSpread, alAimHeight, alSearch, alReaction`） |
| 24 | 案内ロボットと経由点（`hasGuide, gdSpeed, gdSignal, gdMarker, hasGuidePt, gpOrder, gpStop`） |
| 25 | Spawner の始める止まる場所（`spStop`） |
| 26 | 敵の攻撃の値（`oppAtkRange, oppAtkDamage, oppAtkInterval`）と Boss（`hasBoss, bsName`） |
| 27 | MeshRenderer のサブメッシュごとの当たり判定なし（`mshNoCollision`） |
| 28 | 経路探索の範囲 NavBounds（`hasNavBounds, nbHalfX, nbHalfY, nbHalfZ, nbCell, nbStep`） |
| 29 | ScreenUI の2・3つ目のボタン（`uiButton2, uiNext2, uiButton3, uiNext3`） |
| 30 | Ally の Behavior Tree の木（`alTree, alTreeTank, alTreeDPS, alTreeSupport`。AI-7c） |
| 31 | AI の目と耳（`alUsePerception, hasPerception, pcSight, pcLoseSight, pcAngle, pcNear, pcMaxAge, pcInterval, pcTraces, pcHear, pcUseHearing, pcUseDamage`。AI-8d）。版 30 以前は `alUsePerception` が true、AIPerception は無し（Play の始めに Ally が既定の値で付ける） |
| 32 | 手に持つ武器のモデル（`hasWeaponModel, wmMesh, wmBone, wmVisible, wmScale, wmPos, wmRot, wmFpPos, wmFpRot`。見た目-1） |

- **項目を置き換えたときの読み方（版 16 の例）**：`shSpecPower` は `if (g_loadSchema >= 12 && g_loadSchema <= 15)` で古い版のときだけ読む。`shRoughness` は初期値 −1（ファイルに無かった印）にしておき、`FromDTO` でマイナスなら `RoughnessFromSpecularPower` で換算する。cereal の JSON は名前で探すので、読む順番がファイルの並びと違っても読める。
- `ShadingMode` は数値で保存している。**並び順を変えない**（増やすときは末尾）。
- Prefab のインスタンスが個別に持つのは **名前と Transform だけ**。それ以外は Scene を読むたびに Prefab の内容で作り直す（Prefab が見つからない場合だけ、Scene に保存した内容で復元）。インスタンスに付けた Component も、「Prefab に反映」をしないと残らない。
- 保存されない項目（今のところ）：Opponent の `attackHitDelay, attackMoveLock, deathDelay` など（`attackRange, attackDamage, attackInterval` は版 26 から保存する）、Player の各値、SkinnedMesh の再生位置と `playing`、Animator の `playing`。ロールの Component（Tank / DPS / Support）と `LifeStateComponent` は Play の始めに PartySetup が付けるので保存しない（武器の値は `Game/Weapon.cpp` の表）。

---

## 9. 描画・数学の決まり

- 左手系、Y が上。回転はオイラー角（度）。ワールド行列は `S * R * T`。
- DirectXMath の**行ベクトル形式**。シェーダへは `XMMatrixTranspose` して渡し、HLSL では `mul(ベクトル, 行列)`。
- glTF の行列は `m[i][j] = data[i * 4 + j]` で読む（これで行ベクトル形式として正しくなる）。
- スキニング：`palette[i] = inverseBind[i] * globalPose[i]`。ボーンは最大 128。4ボーンまで。
- `SkinnedVertex` は 80 バイト（position 0 / normal 12 / color 24 / uv 40 / bones(uint×4) 48 / weights 64）。
- シャドウマップ：2048、平行投影、バイアス 0.0025、3×3 PCF。**影が出る範囲はカメラに追従する正方形**（一辺は `SceneLighting::shadowRange`、既定 30m。Environment パネルの「影の範囲」）。
  - 中心は「カメラ位置から水平な前方へ `range × 0.35` 進めた点」（後ろより前を広く取る）。ライトの位置は中心から光と逆向きに 25m、奥行きは 0.1〜60m。
  - **中心はシャドウマップ1画素ぶん（`range / 2048`）の刻みに丸めている。** 丸めないと、カメラが動くたびに影の縁がちらつく。行列を作っているのは `ViewportPanel::RenderScene` の先頭。
  - シェーダ側（`ShadowFactor`）は、範囲の外（横・奥行きとも）を「影なし」にし、端から 15% は影を薄くして消す。
- カメラ：FOV 60度、near 0.1 / far 100
- スキン付きGLB：パーツごとに分かれたモデル（複数の skin+mesh ノード）に対応。アニメが別ファイルの場合は `animPath` に指定し（複数可）、**ボーン名**で対応付ける。同じ名前のクリップが重なったら、後から来たほうを捨てる（グラフはクリップを名前で探すため）。
- 面の向き：**外から見て時計回りが表**（D3D の既定）。既定の立方体も、手持ちの GLB も、この向きで確認済み。カメラ行列はすべて左手系（`...LH`）。

### シェーダの持ち方
- **HLSL は `Shader/` の `.hlsl` / `.hlsli`**（一覧は4章）。**ビルド時に** VS の FxCompile が `Data/Shader/<ファイル名>.cso` にコンパイルし、**実行時に** `ShaderLoader`（`CreateVertexShaderFromCso` / `CreatePixelShaderFromCso`）が読んでシェーダを作る。エンジンのコードに `D3DCompile` は残っていない（`d3dcompiler` を使うのは `imgui_impl_dx11.cpp` だけ）。
  - プロジェクト全体の既定（`Game.vcxproj` の `ItemDefinitionGroup`）：Shader Model 5.0、出力 `Data\Shader\%(Filename).cso`、エントリ関数は既定の `main`。**1ファイル＝1シェーダ**で、どの `.hlsl` も関数名は `main`。
  - **「シェーダーの種類」（頂点／ピクセル）はファイルごとのプロパティ**で、ユーザーが VS で設定する（Debug・Release の両方）。`.hlsli` は「ビルドに含めない」（`None`）。
  - 新しい `.hlsl` を足す手順：ユーザーが VS で追加して中身を貼る → 「エンコード付きで保存」で UTF-8（シグネチャなし）にする → プロパティで種類を設定。
  - `.cso` が見つからないと、VS の「出力」に `[Shader] not found: Data/Shader/X.cso (...)` と出て、その部分が描かれない（空なら背景はクリア色のまま）。HLSL の文法エラーは**ビルドエラー**として出る（実行時ではない）。
  - `Data/Shader/*.cso` は Git 管理下（ビルドで上書きされる）。
- **`.hlsl` / `.hlsli` の文字コードは UTF-8（BOM なし）**。fxc で確かめた結果：
  - **BOM 付き** → `error X3000: Illegal character in shader file`。`.hlsli` に BOM があると、それを include した側で `unexpected #endif` や「型を解決できません」になる。
  - **Shift-JIS** → 日本語コメントの最後の文字の2バイト目が `\`（`表` `ソ` `能` など）だと、**次の行まで黙ってコメントになる**（エラーが出ないぶん危ない）。
  - **一覧には「UTF-8 シグネチャ付き」（＝BOM 付き。ダメ）と「UTF-8 シグネチャなし」（OK）が並んでいて、間違えやすい**（M-3 で `Common.hlsli` が BOM 付きになり `Illegal character` が出た）。手順には必ず「シグネチャ**なし**」を強調して書く。
  - **VS で新規作成して貼り付けると BOM 付きか Shift-JIS になる。** 貼った後に「ファイル → 名前を付けて保存 →『上書き保存』の▼ → エンコード付きで保存」で「Unicode (UTF-8 シグネチャなし) - コードページ 65001」を選んで保存してもらう（コードは本文に載せ、ユーザーがコピペする流れ）。
  - まとめて変換するコマンド（UTF-8 として読めないファイルだけを Shift-JIS から変換する）：
    ```
    cd /c/Users/2240192/Desktop/Work/Shader && for f in *.hlsl *.hlsli; do if ! iconv -f UTF-8 -t UTF-8 "$f" >/dev/null 2>&1; then iconv -f CP932 -t UTF-8 "$f" > "$f.tmp" && mv "$f.tmp" "$f" && echo "converted: $f"; fi; done
    ```
- **メッシュ用のシェーダは `#include` で組み立てる。**
  - 頂点シェーダ（`MeshVS` / `SkinnedMeshVS` と、それぞれの `...OutlineVS`）は、`MeshVertex.hlsli` / `SkinnedVertex.hlsli` の `ToWorld`（ワールド位置と法線。スキンドはここで `Skin()`）を呼び、`Common.hlsli` の `MakePSIn` / `MakeOutlinePSIn` で出力を作る。
  - ピクセルシェーダは静的・スキンドで共通：`SurfacePS`（`ShadeSurface` の結果＋法線）、`OutlinePS`（単色＋法線）。
  - **見た目の式を変えるときは `Lighting.hlsli` だけ直せば、静的・スキンドの両方に効く。**
  - **影のスキニングも `Skinning.hlsli` の `Skin()` を使う**（本描画と同じ計算・同じ `palette`。影は姿勢に合わせて動く。確認済み）。
- **C++ と HLSL で形をそろえる組**（片方だけ直すと値がずれる。並び・型・16 バイト境界を合わせる）：
  - `ShaderCommon.h` の `ObjectCB` ⇔ `Common.hlsli` の `cbuffer ObjectCB`
  - `SkinnedMeshShader.cpp` / `EngineShadowMap.cpp` の `BoneCB` ⇔ `Skinning.hlsli` の `cbuffer Bones`（128 個）
  - `EngineShadowMap.cpp` の `SCB` ⇔ `Shadow.hlsli` の `cbuffer ShadowCB`
  - `EngineSkybox.cpp` の `SkyCB` ⇔ `Skybox.hlsli`（最後が `skyParams`）、`PostProcess.cpp` の `PostCB` ⇔ `PostProcess.hlsli`
  - `ObjectCB` の最後は `sky`（空の明るさ・回転の cos / sin）。項目を足すときは `sky` の後ろに、C++ と HLSL の両方へ
  - 入力レイアウト（`MeshShader.cpp` / `SkinnedMeshShader.cpp` / `EngineShadowMap.cpp`）⇔ 各 `VSIn` のセマンティクス。レイアウトは読み込んだ `.cso` のバイトコードで作る。
- スロット：`b0`＝`ObjectCB`（オブジェクト＋ライト＋カメラ位置＋描き方）、`b1`＝ボーン、`t0`＝テクスチャ、`t1`＝シャドウマップ、`t2`＝映り込み用のぼかした空（`specular_pmrem`）、`t3`＝映り込みの強さの表（`lut_ggx`）、`s0`＝通常（線形・繰り返し）、`s1`＝影用の比較サンプラ、`s2`＝映り込み用（線形・端で止める）。`t2`/`t3` があるかは `params.w`（`SetEnvironment` で両方そろったら 1）。ポストプロセスは別で、`b0`＝`PostCB`、`t0`＝色、`t1`＝法線、`t2`＝深度、`s0`＝ポイント・端で止める。
- **描き方のデータの流れ**：`ShaderComponent`（Scene）が `ShadingParams`（Graphics）を1つ持つ → `RenderSystem` が取り出して `Draw` に渡す → `FillShading` が `ObjectCB` に詰める。Graphics 側は Component を知らない。
- **描き方の項目を足すときに直す場所**：`ShadingParams.h` → `ShaderCommon.h`（`ObjectCB`・`FillShading`）→ `Shader/Common.hlsli`（`cbuffer ObjectCB`）→ `Shader/Lighting.hlsli`（式）→ `InspectorPanel.cpp`（Inspector）→ `StageSerializer.cpp`（版を +1）。`MeshShader` / `SkinnedMeshShader` / `RenderSystem` は触らなくてよい。

### ライティングと材質（`ShadeSurface`）
- **Lit**：`下地 ×（アンビエント＋平行光×影）` ＋ スペキュラ（GGX）＋ リムライト ＋ 映り込み（IBL）。
- **Unlit**：テクスチャ × 色そのまま。
- **Toon**：ハーフランバートを `toonThreshold` で2色に分ける（陰には `toonShadeColor` を掛ける）。シャドウマップの影も同じ「陰の色」になる。スペキュラ・リムは 0.5 を境に2値化。任意でテクスチャの単純化（周り8点との平均 → 明るさを段階に丸める。色相は保つ）。
- **metallic / roughness**（M-2・M-3 で直した。PBR の式を LDR・ガンマ空間のまま使っている）：
  - **ハイライトは GGX**（D：GGX、G：Smith / Schlick-GGX、F：Schlick のフレネル）。光の総量が roughness によらず同じなので、なめらか＝小さく強い、粗い＝大きく弱い。前の Blinn-Phong は粗いほど全体が白っぽく光っていた。拡散光が π で割っていないので、ハイライトも π 倍して釣り合わせている。roughness の下限は 0.05。
  - 反射率 `f0` は非金属 0.04、金属は下地の色。metallic で拡散（下地の色）が消える。
  - **強さ `specScale = lerp(specularStrength, 1, metallic)`**：非金属は「ハイライトの強さ」（1 が現実の強さ、0 なら出ない）、金属は必ず 1。映り込みにも同じ倍率が掛かる。
  - **映り込み（IBL、スプリットサム）**：`EnvironmentColor(r, rough)`＝`specular_pmrem` を `lod = rough × (ミップ数 − 1)` で読んで `HdrToScreen`、`EnvironmentBrdf`＝`f0 × A + B`（`lut_ggx` を `(N・V, rough)` で読む。r = A、g = B。上の行が rough 0 であることを中身で確認済み）。景色が無いとき（`params.w` = 0）は前のグラデーションの空と `f0`。
  - **Toon**：ハイライトの形は GGX の「真ん中に対する割合」を 0.5 で2値化（大きさは roughness）、粗い面は `0.0625 / α²` で暗くする（roughness 0.5 以下は最大）。金属の映り込みは景色を roughness 0.5 以上でぼかして明るさを3段に丸める（`PosterizeBrightness`）。非金属には映り込みを足さない。
- グラデーションの空（3色と式）は `SkyColor.hlsli` の1か所だけ（空の描画 `SkyboxPS` と `Lighting.hlsli` の両方が include する）。今は空の画像が読めなかったときの代わり。

### 空（`EngineSkybox` と `EnvironmentMap`）
- **空は HDR のキューブマップ**（`Data/Sprite/IBL_PureSky/skybox.dds`。1024²・RGBA16F・ミップ 11・6面）。どのフォルダを使うかは `EnvironmentMap.cpp` の `kIblFolder`（`"IBL"` にすると野原の写真）。`ViewportPanel` が `EnvironmentMap envMap` を持ち、`skybox.Render(..., envMap.Sky())` に渡す。映り込み用の `envMap.Specular()`（`specular_pmrem.dds`）と `envMap.BrdfLut()`（`lut_ggx.dds`、2D）は `shader.SetEnvironment(...)` / `skinnedShader.SetEnvironment(...)` で渡す。
- 読めなかったら `Sky()` が nullptr になり、空は前のグラデーションで描かれる（`SkyCB.camPos.w` が 0）。VS の「出力」に `[DDS] ...` と理由が出る。
- `SkyboxPS` は `HdrToScreen`（露出 → ACES の近似のトーンマップ → 1/2.2 のガンマ）で画面の色にする。HDR の値は上限が無い（曇り空は最大 5 くらい、`IBL` の太陽は約 57000）。
- **空の明るさと回転**（M-4）：`SceneLighting::skyExposure`（露出の倍率、既定 1）と `skyRotation`（Y 軸まわり、度、既定 0）。Environment パネルの「空」の欄で編集し、`Environment.json` に保存する。`SkyShaderParams(lighting)` が `(明るさ, cos, sin, 0)` を作り、空（`SkyCB.skyParams`）と映り込み（`ObjectCB.sky`。`MeshShader` / `SkinnedMeshShader` が `SetLight` で受け取る）の両方に同じ値を渡すので、空と映り込みは必ず一緒に回り、一緒に暗くなる。回転は `RotateSkyDir`（空を +θ 回す＝見る向きを −θ 回して読む）。
- **DDS は自作の `DdsTexture` で読む。** DirectXTex は使わない：`DirectXTex.lib` は /MDd（DLL 版の実行時ライブラリ）、Game は /MTd（静的版）なので、リンクすると LNK2038 になる。`DdsTexture` が読めるのは圧縮していない形式（RGBA16F / RGBA32F / RG16F / RG32F / R32F / RGBA8 / BGRA8）、2D とキューブ、ミップ付き、旧形式と DX10 のヘッダ。
- キューブの面の向きは D3D の標準（+X, −X, +Y, −Y, +Z, −Z）のまま、ワールドの向きで読む（上下は確認済み。左右が写真と鏡になっているかは未確認だが、空なので目立たない）。
- **アウトライン（背面法）**：`outlineWidth > 0` の Entity は、本描画の直後に同じ `Draw` の中でもう1回描く。法線方向に押し出した形を `CULL_FRONT`（裏面だけ）で単色描画。定数バッファもボーンも本描画のものを使う。太さはワールドの長さ。

### 描画の流れ（`ViewportPanel::RenderScene`）
1. **シャドウパス**：カメラに追従するライト行列を作り、ライトから見た深度をシャドウマップに書く（静的 → スキンド）。
2. **`rt.Begin`**：シーン用の描画先（色・法線・深度）をクリアし、**色だけ**を描画先にする。
3. **空**：色だけを描く（空のシェーダは法線を書かないため）。空のキューブマップは `t0`／サンプラは `s0`（空専用。線形・端で止める）。
4. **`rt.BindSceneTargets`**：色＋法線の2枚を描画先にする（MRT）。
5. **静的メッシュ → スキンドメッシュ**：`SurfacePS` / `OutlinePS` が色（`SV_TARGET0`）とワールド法線（`SV_TARGET1`。`×0.5+0.5`、a=1 が「物がある」印）を同時に書く。
6. **ポストプロセス**：`postProcess.Apply(context, rt, finalRT, postSettings, proj)`。`rt` の色・法線・深度を読んで `finalRT` に書く。**Viewport に表示するのは `finalRT`。**

- **`RenderTexture` は2種類**（`Create` の4つ目の引数 `forScene`）。`true`＝シーン用（色＋法線＋深度。3つとも SRV で読める。深度は `R24G8_TYPELESS` で作り、DSV と SRV で形式を分けている）、`false`＝色だけ（深度なし。`finalRT`）。
- **同じテクスチャを読みながら書くことはできない。** だから描画先が2枚要る。`Apply` の最後で SRV を外している（次のフレームでまた描画先にするため）。
- **ポストプロセスの中身**（`Shader/PostProcessPS.hlsl`。`PostProcess.cpp` が画面を覆う三角形を1枚描く）：彩度 → エッジ検出の輪郭線（任意）。確認用の表示モード（完成 / 法線 / 深度 / エッジ）がある。
- **エッジ検出**：周り4方向と比べる。深度は「2階の差分（両隣の合計 − 中心の2倍）」を使う。深度バッファの生の値は平らな面の上で一定の割合で変わるので、床を浅い角度で見ても 0 になる。段差は距離に対する割合に直してからしきい値と比べる。法線は `1 − dot`。遠くの線は薄くして消す。
- 深度から距離への変換は `proj._43 / (深度 − proj._33)`（near / far を別に渡さず、射影行列の要素から求める）。
- グリッド・ギズモ・HP バーなどは ImGui で画像の上に重ねているので、ポストプロセスは掛からない。

---

## 10. 既知の制限・気づいている問題

- `Game.vcxproj` に、存在しないファイル `External\SphereCast\Include\SphereCast.h` の登録が残っている（ビルドには影響しない）。
- **日本語のコメントが壊れているファイルが2つある**（2026-11-09 に発見）：`Components/PlayerComponent.cpp`（コミット `53f5734` から）と `Systems/RenderSystem.cpp`（`cce8561` から）。Shift-JIS のファイルを UTF-8（BOM 付き）として保存し直したときに、日本語の部分が空白と記号に置き換わった（コードは無事で、ビルドも通る）。元のコメントは、その直前のコミットから読める（例：`git show b7bf732:Source/Engine/Components/PlayerComponent.cpp`）。PlayerComponent は 1-2a で直した。**`Editor/ViewportPanel.cpp` もコミット `da24c3c` で同じように壊れた**（メモ帳で開いて貼ったため。2章のミスの表）。直したファイル（UTF-8 BOM）は 2026-11-10 に渡し済み。
- **グラフ `Player1`（Player と Ally が使う）の倒れる遷移のパラメータが `Death`**。コードが渡すのは `Dead` なので、倒れるアニメにならない。Anim Graph パネルでパラメータの名前を `Dead` に変えて保存すれば直る（名前を変えると遷移の条件も付け替わる）。2026-11-10 にユーザーへ伝えた。
- AI 仲間の HitboxComponent は付け直したときに初期値になり、見た目（Player と同じロボット）より小さい。Player の値（胴 0〜1.42、太さ 0.35、頭 2.0・0.39）に合わせるとよい。
- 外部ライブラリの Tracy / DirectXTex、`imgui_demo.cpp` は、今のエンジンからは使われていない。
- `GraphicsDevice.cpp` の `Present(0, 0)` は VSync オフだが、横のコメントは「VSync ON」のまま。
- **時間・FPS**
  - FPS は 60 固定だが VSync はオフなので、カメラを速く回すとティアリングが見えることがある。
  - `dt` の上限は 0.1 秒（`kMaxDeltaTime`）。10FPS を下回るほど重いと、ゲーム全体がゆっくりになる（ワープしない代わり）。止まっていた間の `playTime` も 0.1 秒ぶんしか数えない。
  - ゲームの更新は固定ステップではない（可変 `dt`）。重力とジャンプは「速度→位置」の順の計算なので、`dt` によってジャンプの高さが少し変わる（60FPS で約 1.15m）。
  - 編集用のカメラ（`EditorCamera.cpp`）は `io.DeltaTime` をそのまま使っている（上限なし）。
- **描画まわり**
  - `ShaderComponent` は Entity 単位。サブメッシュごと（鎧だけ金属、など）には分けられない。
  - glTF のメタリック／ラフネスは読んでいない。手持ちのモデルの値はほぼ変換ツールの既定値（0.2 / 0.8、または未指定）なので、読んでも部位の差は出ない。
  - 金属の映り込みは空だけ（周りの物は映らない。屋内でも空が映る。影の中でも暗くならない）。
  - 背面法のアウトラインは、太さがワールドの長さなので遠くで細くなる。角で法線が分かれているメッシュ（立方体）は角で線が途切れる。スケールがマイナスの Entity は塗りつぶされる。
  - エッジ検出の線にアンチエイリアスは無い。色の違いは見ていない。面ごとに法線が分かれたローポリは線が多く出る。
  - Toon の陰は2色だけ。`toonThreshold` を 0.5 より下げるなら `receiveShadow` を外す（自分の影で境目がガタつく）。
  - ライティングは LDR・ガンマ補正なしのまま。強さを上げすぎると白く飛ぶ。
  - 影：「影の範囲」を広げると粗くなる（30m で約 1.5cm、60m で約 3cm 単位）。中心から光源側へ 25m より高い物は影を落とさない。Toon の影は2値化しているので、範囲の端でやや唐突に消える。シャドウマップの大きさ `2048` は `Lighting.hlsli`（`texel = 1.0 / 2048.0`）にも書いてあり、変えるときは C++ と両方を直す。
  - 影の形は光の角度で決まる。今の光の向き（-0.4, -1.0, 0.35）は高さ約 62° なので、影は足元に短くまとまり、手足の動きが分かりにくい。動きを見せたいなら Environment の「光の向き」で光を低くする（例：(-1.0, -0.45, 0.2) で約 24°、影は身長の約 2.3 倍）。
  - 一人称のプレイヤーの影は、`fpHideBone` を潰した後の姿勢を使うので、頭が無い。
  - `ViewportPanel::Initialize` は各シェーダの `Initialize` の戻り値を見ていない（`.cso` が無くても起動は続き、その部分が描かれないだけ）。
  - シェーダのホットリロード（`ShaderHotReload`、`ViewportPanel::ReloadShaders`）は作業中。コミットはされているが、2026-11-09 時点では `Engine` が `ShaderHotReload` を持っているだけで、`Initialize` / `Update` も `ReloadShaders` も呼ばれていない（まだ動かない）。それまでは `.hlsl` を変えたらビルドして起動し直す。
- IBL 用の DDS は2組（どちらも Git 管理下。1組 約 270MB）：`Data/Sprite/IBL/`（野原の写真）と `Data/Sprite/IBL_PureSky/`（曇り空。元の `overcast_soil_puresky_2k.hdr` も入っている）。中身はどちらもキューブ 1024²・RGBA16F・ミップ付き、`specular_pmrem` は事前計算済み、`lut_ggx` は 1024² の RGBA8。**今使っているのは `IBL_PureSky/` の `skybox.dds`（空の描画）・`specular_pmrem.dds` と `lut_ggx.dds`（映り込み）**。`diffuse_iem`（空から来る拡散光）はまだ使っていない（環境光は一様な色のまま）。布用の `sheen_pmrem` / `lut_charlie` / `lut_sheen_e` は使い道がない。
- 空を回しても、光の向き（`lightDir`）は一緒に回らない（太陽と影の向きを合わせるなら手で直す）。空の回転は Y 軸まわりだけ。「空の明るさ」は空と映り込みにだけ効き、メッシュの環境光・光の強さとは別。
- 曇り空なので太陽ははっきりしない。`IBL`（野原）の太陽の向きは (0.533, 0.753, 0.386)（高さ約 49°）、`IBL_PureSky` のいちばん明るい所は (0.805, 0.569, −0.167)（約 35°）。光の向き（`SceneLighting::lightDir`）は空とは別に設定する（自動では合わせない）。
- **アニメーション**
  - Blend Space は1軸だけ（2D は無い）。ルートモーション、IK は無い。
  - 状態の中にステートマシンは入れられない。モンタージュは同時に1つ。
  - 通知をゲーム側が受け取るのは1フレーム後。
  - Animation パネルのタイムラインは、グラフを使っていない Entity のときだけ。
  - Anim Graph パネルは選んだ Entity のグラフを直接編集する。同じグラフのファイルを使うほかの Entity には、保存して読み込み直すまで反映されない。
- ヒットボックスは体の中心線に固定。ボーン（頭など）に追従しない。
- 足元の地面の高さを調べる関数（`FindGround`）が、`AllyComponent.cpp`・`OpponentComponent.cpp`・`GuideComponent.cpp` に同じ形で3つある（それぞれ無名の namespace）。直すときは1か所（`Physics/GroundQuery` など）にまとめる。
- NavGrid は 2D（上下に重なった道は1つ）。範囲は NavBounds で決める（無ければ原点中心 60×60）。作るのは Play の始めだけ（5-4c）。
- プレイヤーの移動・攻撃・カメラ・射撃は `PlayerComponent` 1つに全部入っている（ロールごとの差は未対応）。
- 新しいゲームで足りない土台（0章も参照）：ダウン・蘇生の状態、武器・リロード・アビリティ・クールダウン、親子付け（Attach。`Entity` に `parent` / `children` の欄はあるが未使用。武器を手に持たせるのに要る）、物理（剛体・衝突・トリガ）、ゲーム用の UI（今の HUD は ImGui）、音、エフェクト。
- Play中にコンポーネントを足した／消した結果は、編集用Worldにしか入らない。
- Prefab の Apply / Revert、Component の追加／削除は Undo できない。
- **エディタ**
  - Inspector は、画面外にはみ出た項目も毎フレーム処理している（Debug ではキャラを選ぶと少し重くなる）。閉じた Component は処理しないので、使わない欄は閉じると軽くなる。
  - **Inspector の折りたたみ**（コミット `35a726e`。2026-11-20）：Transform と各 Component の見出しは `CollapsingHeader`（`InspectorPanel.cpp` の `ComponentHeader`。初めは開いている。「削除」は見出しの右端。Transform は削除なし）。開け閉めは ImGui が ID（`PushID("cmp_...")`＝Component の種類）ごとに覚えるので、別の Entity を選んでも同じ種類は同じ状態（起動し直すと忘れる）。名前の下に「すべて開く／すべて閉じる」（`g_foldRequest`。押したフレームだけ効く）。MeshRenderer のサブメッシュの一覧は別の `TreeNode`（12 個以下なら初めから開く。開け閉めはモデルごと＝`PushID(assetId)`）で、開くと 12 行の枠の中を `ImGuiListClipper` でスクロール（見えている行だけ作る）。**新しい Component の欄を足すときは、`BulletText` ではなく `ComponentHeader` を使う**（7章）。
  - `GlobalSkinnedCache().GetOrLoad` は呼ぶたびにキーの文字列を作る（Inspector などで毎フレーム数回呼ばれる。今は問題になっていない）。
  - パラメータ欄など一部は、文字の幅を数値（px）で決めている。フォントを変えたら見直す。

---

## 11. これからやる予定（セッションを分けて進める）

### セッション間の引き継ぎ（2章「分野をまたぐ作業の引き継ぎ」）
受けた側は、作ってコミットされたら「状況」を「済み」にする。済んだ行は、しばらくしたら消してよい。

| 日付 | から | へ | 中身（つなぐ所） | 状況 |
|---|---|---|---|---|
| 2026-11-30 | ゲーム | AI | **AI Editor を始める**（12章）。最初は AI 仲間（`AllyComponent`）の判断を Behavior Tree に移す計画を立てる：全体の分け方・最初の小さな1歩・`AllyComponent` をどちらのセッションが持つか、をユーザーに出す。今の判断（追従・攻撃・Support の回復・起こしに行く予約・タクティカルリロード・向く順番）と同じ動きを保つ。つなぐ所：`Components/AllyComponent.*`、`LifeStateComponent`（予約・蘇生）、`Game/Weapon`・`Game/WeaponTrace`（撃つ・見えるか）、`Game/Team.h`、`AI/EngineNavGrid`、`Game/MatchStats`（回復量を数えている行は残す） | 計画は済み（2026-11-30。12章「AI 仲間の判断を BT に移す計画」）。AI-1 から実装 |
| 2026-12-01 | AI | ゲーム | （知らせ）AI-7c で `Components/PartySetupComponent.cpp` に1行足した：AI 仲間を作ってロールを付けた直後に `allyAI->AssignRole(role)`（AI がロールの木を選ぶため。ユーザーの指示）。ほかは変えていない。PartySetup を直すときはこの行を残す | AI-7c と一緒に渡した。コミットされたら済み |
| 2026-12-07 | AI | Animation | **StateMachineBehaviour**（Unity と同じ、ステートに付けて Enter / Update / Exit で呼ばれる部品）を Anim Graph のステートマシンに足す計画。計画は `C:\Users\2240192\Desktop\Claude_deliver\SMB-plan\StateMachineBehaviour_計画.md`（SMB-1 呼ばれる仕組み → SMB-2 基本の Behaviour と表 → SMB-3 保存＝グラフの版 8 → SMB-4 エディタ。目安 3.5〜4.5 日）。つなぐ所：`AnimStateMachineNode::StartTransition`（入った・出た）、`AnimationSystem::Update`（Play 中だけ呼ぶ引数を足す。`Engine.cpp` に1行）、`AnimatorComponent::events` / `WasFired`（出来事をゲームへ）。始める前にユーザーが決めること：Exit の時刻（遷移の始まり＝おすすめ／ブレンドの終わり）、Behaviour にどこまでさせるか（パラメータと出来事だけ＝おすすめ）、始める時期 | 計画のみ（始めるかはユーザーが決める）。受けるセッション：Animation |
| 2026-12-11 | AI | ゲーム | （知らせ）AI-8b で、ゲームのファイル2つに出来事を伝える行を足した（ユーザーの指示）：`Game/Weapon.cpp` の `FireWeapon` が1発目に当たった物を覚え、撃つたびに `ReportNoiseEvent(ctx.world, origin, 1.0f, ctx.self.id, firstHit)`（銃声）。`Components/OpponentComponent.cpp` の攻撃が HP を減らしたときに `ReportDamageEvent(ctx.world, target->id, self.id, t->position)`（`if` の中を波かっこにした）。どちらも `#include "Engine/AI/AIStimulus.h"`。直すときはこの行を残す。新しい音・攻撃（段階 7 のボスの攻撃など）も同じ関数を1行呼ぶと AI 仲間が気づく | AI-8b と一緒に渡した。コミットされたら済み |
| 2026-12-14 | AI | ゲーム | （知らせ）AI-9d で `Game/WeaponTrace.cpp` の `TraceShot` を直した（ユーザーの指示）：撃つ位置が**味方の**ヒットボックスの中にあるとき、その味方だけ素通りする（無名 namespace の `IsInsideHitbox`）。重なった AI 仲間が撃てなかったため。プレイヤーの弾・回復の線にも効く（重なっている味方は回復の線の的にならない）。離れた味方で弾が止まる決まりは変えていない | 済み（コミット `7887665`） |
| 2026-12-14 | ゲーム（見た目） | AI | （知らせ）見た目-1 が **Scene の版 32** と `InspectorPanel.cpp`・`StageSerializer.cpp`・`ViewportPanel.cpp` を使う。コミットされるまで、AI のセッションはこの3つのファイルと保存の版を変えない。次に版を上げるときは 33 から。※ 2026-12-14 に見た目-3 が **版 33** を使う（`StageSerializer.cpp`・`ViewportPanel.cpp`・`RenderSystem.cpp`）。コミットされるまで触らない。その次は 34 から | 版 32 は済み（`98df9d7`）。版 33 は渡した |
| 2026-11-30 | AI | Animation | （任意・急がない）Anim Graph のキャンバスの共通の処理（パン・ホイールの拡大縮小・方眼・文字の拡大）を、AI のセッションが AI-7a で作る `Editor/NodeCanvas` に移すか検討する。つなぐ所：`Editor/NodeCanvas.h`（AI-7a で中身が決まる）、`AnimGraphCanvas.cpp` の `AddTextZ` `TextSizeZ` `ApplyWheelZoom` `DrawCanvasBackground` | AI-7a の後に。受けるセッション：Animation |

**最優先は 0章のロードマップ**（協力型 PvE のゲーム作り）。段階 1「3人チーム」・2「基本の AI 戦闘」・4「ダウン・蘇生」・5「ウェーブ・勝敗」（Title から Result まで一周。2026-11-30）は済み。段階 3「武器」は仕組みだけ済み（武器の種類と値はキャラのモデルが決まってから）。**次は AI Editor（AI のセッション。12章）**。段階 6「アビリティ」はその後（2026-11-30 にユーザーが決めた。計画はまだ。始めるときに全体の分け方とユーザーの決めることを出す。エフェクト・音が関わるので、2章「分野をまたぐ作業の引き継ぎ」に沿って分ける）。**AI のセッションが `AllyComponent` を触っている間、ゲームのセッションは `AllyComponent.*` を変えない**（同じファイルを2つのセッションで同時に直さない）。各段階はさらに小さく分け、1つずつビルドと動作確認をする。資料の優先度は、ロール選択・チームと AI 仲間が最優先、武器・HP と蘇生・ウェーブ・HUD が高、アビリティが中〜高、敵・ボスと演出が中、AI の集合指示が低〜中（基本の AI ができてから）。

**AI Editor**（12章）：AI を本格的にするための計画（Blackboard → Pathfinding の確認 → Perception → BT の Runtime → BT のエディタ → Utility AI → EQS → Debugger）。**段階 5 の後、段階 6 より先に始める**（2026-11-30 にユーザーが決めた）。AI のセッションが担当し、AI 仲間から始める（12章の最後の「ぶつかる所」）。

以下はエンジン側の残り（ゲーム作りで必要になったときに取り組む）：

- ~~本格的なシェーダ~~ → **一区切り済み**。残っている候補：
  - 部位ごとの材質（`ShaderComponent` をサブメッシュ単位に）
  - ~~HLSL をファイルに出す~~ → **済み**（`Shader/*.hlsl` → ビルドで `.cso`。コミット `f5ac873`）。ホットリロードは作業中
  - ~~metallic / roughness の見え方を直す~~ → **M-1〜M-3 で済み**（空のキューブマップ、GGX のハイライト、IBL の映り込み）。M-4（Environment に「空の明るさ」「空の回転」）も済み。残りの候補：`diffuse_iem` で環境光を空から取る、Toon の金属の段の調整
- ~~アニメーション（ブレンド、ステートマシンなど）~~ → **一区切り済み**（Animator、クロスフェード、ノードの木、Blend Space 1D、ステートマシン、LayeredBlend、エイムオフセット、ノードエディタ、通知、モンタージュ、グラフのアセット）。残っている候補：Blend Space 2D、ルートモーション
- ~~ファイルの分割・フォルダ整理・エディタの日本語化・FPS 固定~~ → **済み**
- 当たり判定（ボーン追従のヒットボックスなど）
- ~~プレイヤーのキャラごとの攻撃方法・移動方法~~ → 0章のロードマップ（段階 3 武器・段階 6 アビリティ）に入った
- （必要になったら）ゲームの更新を固定ステップにする（物理を作るとき、60FPS を下回るほど重くなったとき）。入力の「押した1フレーム」を取りこぼさない工夫が要る
- ~~（必要になったら）Inspector の Component を折りたためるようにする（`CollapsingHeader`）~~ → **済み**（コミット `35a726e`。10章「エディタ」）

---

## 12. AI Editor（将来の計画。2026-11-13 にユーザーから受け取った）

**基準の資料**：`C:\Users\2240192\Desktop\AI_Editor_Project_Specification_for_Claude.docx`（2026-11-13）。AI の挙動を本格的にするために、エディタと AI の技術をエンジンに入れていく計画。細かい所はこの資料に従い、**資料の「既存の状態」は実際のコードで確かめる**（0章の資料と同じ扱い）。

### 目的
ゲームの敵 AI・味方 AI を、コードを書き換えるだけでなく、エディタで目で見ながら設定・編集・確認できるようにする。次の5つを、別々の道具にせず、**共通の AI Runtime・Blackboard・データ形式**でつなげる。一度に全部は作らず、段階的に足す。

| システム | 役割 | エディタでしたいこと |
|---|---|---|
| Behavior Tree | 行動の流れ | ノードの配置・接続・条件・Task の設定、実行中のノードの表示 |
| Utility AI | 複数の行動の優先度をスコアで比べる | Action の追加、評価条件、スコア・カーブ、今のスコアと選ばれた Action の表示 |
| AI Perception | 視覚・聴覚・ダメージで周りを知る | 方式のオン・オフ、距離・角度・しきい値、視界コーン・認識した相手・音の範囲の表示 |
| Pathfinding | 障害物を避けて目的地へ | 歩ける所・障害物・経路・Waypoint・目的地・再計算の表示 |
| EQS（Environment Query System） | 周りの候補地点を評価して選ぶ | Generator・Test・重み、候補とスコアの 3D 表示、選んだ地点 |

### 全体の形（層）
- **AI Editor**（作る・編集・保存・読み込み・デバッグ表示）→ **AI Data / Asset**（BT・Utility・Perception・EQS の設定）→ **AI Runtime**（データを読んでゲーム中に AI を動かす）→ **Game / Engine Systems**（Entity・Component・Transform・当たり判定・Navigation・Animation）。
- エディタの UI と AI の実行の処理を密にくっつけない。エディタ無しでもゲームが動く形にする（今の Anim Graph と同じ考え方：アセット＋Runtime＋編集画面）。
- **Blackboard**：AI が判断に使う情報の Key-Value の入れ物。BT・Utility・Perception・EQS の受け渡しの土台。Key の例：`TargetActor`（Entity ID）、`TargetLocation`、`HasTarget`、`LastKnownLocation`、`Health`、`MoveLocation`、`BestCoverLocation`。型の安全さ、未登録の Key、値が変わったときの通知、Entity の参照の寿命（`EntityId` の generation が使える）、保存の方法は、エンジンに合わせて決める。

### 各システムの要件（資料の 4章）
- **Behavior Tree**：最初のノードは Root / Selector / Sequence / Condition / Task。結果は Success / Failure / Running。後で Decorator・Service・Abort（条件が変わったら実行中を止める）。エディタ：ノードの追加・削除・移動・接続、選んだノードの詳細の編集、保存・読み込み、実行中のノードを光らせる。
- **Utility AI**：攻撃・回復・逃げるなどの Action に、体力・距離・弾・味方の状態からスコアを付け、高いものを選ぶ。BT の戦闘中の Task から呼んで選択を任せる案（BT と役割を重ねない）。
- **AI Perception**：Sight（距離・視野角・遮蔽物）、Hearing（音の位置・大きさ・減衰）、Damage（攻撃された・攻撃者・位置）。結果を Blackboard に書く。
- **Pathfinding**：**まず今の A* / NavGrid を調べてから**。広げるか NavMesh（Recast & Detour も候補。決定ではない）にするかを比べる。
- **EQS**：Generator（候補を作る）・Context（自分・相手・味方など基準）・Test（距離・視線・歩いて行けるか）・Weight / Score。初めの例：遮蔽物を探す、プレイヤーと適当な距離をとる、撃ちやすい位置を探す。候補が経路で行けるかも見る。
- **AI Debugger**（重要）：実行中に AI の Entity を選んで、BT の実行中のノードと結果・失敗の理由、Utility の候補とスコア、Perception の視界と認識した相手・最後に見た位置、経路と目的地、EQS の候補とスコアを見る。最初は大きな専用ウィンドウでなく、Inspector と Viewport への表示から始めてよい。

### 資料の開発の順番（6章。今のコードを見てから調整してよい）
| 段階 | 内容 | 終わりの目安 |
|---|---|---|
| 0 | 今のエンジン・AI・エディタの調査 | 関係するクラス・データ形式・機能・課題の一覧 |
| 1 | AI Core / Blackboard | AI が共通の情報を保存・取得できる |
| 2 | Pathfinding の確認・拡張 | 敵が障害物を避けて目的地へ行ける |
| 3 | AI Perception | 視覚・聴覚・ダメージを検知して情報を更新 |
| 4 | Behavior Tree の Runtime | Selector / Sequence / Condition / Task が動く |
| 5 | Behavior Tree のエディタ | ノードを編集・保存・読み込みしてゲームで動く |
| 6 | Utility AI | 複数の Action をスコアで選ぶ |
| 7 | EQS | 候補地点を作って評価し、いちばん良い所を選ぶ |
| 8 | 統合 AI Debugger | 5つの状態を実行中に見られる |
| 9 | 敵・味方の AI で検証 | 複数の AI の種類で使い回せる |

- **ノードの UI だけを先に作らない。** まず Runtime で最小の AI を動かし、その後でエディタから編集できるようにする。
- **最初の完成目標（MVP）**：敵 AI が①プレイヤーを視界で見つける ②見つけた情報を Blackboard に入れる ③BT で巡回・追跡・攻撃を切り替える ④経路で障害物を避ける ⑤エディタで BT のノードを編集・保存・読み込みできる ⑥実行中の BT と経路を確認できる。これが安定してから Utility AI と EQS。

### 保存（資料の 9章）
- エディタで作った AI の設定は、ゲームで読めるアセットとして保存する。JSON が候補だが、今の Prefab・Serialization を先に調べる（参考：`AnimGraphSerializer` の「版を持ち、その版以降だけ読む」形）。
- 中身：ノードの種類・ID・つながり・パラメータ・参照する Task / Action。読むときに、知らない種類・無い参照・型の違い・輪になったつながりを調べて、分かりやすくエラーを出す。データの版を持つ。

### 資料のフォルダの案（8章。今の構成と名前に合わせて変えてよい）
`Engine/AI/` の下に `Core/`（AIController, Blackboard）、`BehaviorTree/`（BehaviorTree, BTNode, BTSelector, BTSequence, BTCondition, BTTask）、`UtilityAI/`（UtilityAI, UtilityAction, UtilityConsideration）、`Perception/`（AIPerception, SightSensor, HearingSensor, DamageSensor）、`Navigation/`（NavigationSystem, Pathfinding）、`EQS/`（EnvironmentQuery, EQSGenerator, EQSTest）。`Editor/AIEditor/` に AIEditor, BehaviorTreeEditor, UtilityAIEditor, PerceptionEditor, NavigationDebugView, EQSEditor, AIDebugger。
- **`.cpp` の名前は `Source/` 全体で重複させない**（1章の 4）。たとえば `Pathfinding.cpp` などを作る前に検索する。

### 今回は対象外（資料の 10章）
機械学習・強化学習、LLM の会話・生成 AI、大規模な群衆、高度な Squad AI・Director AI、EQS の Generator / Test を全部そろえること、汎用の AI フレームワーク化。**まずルールベースの AI を安定して作り・編集し・デバッグできること。**

### 資料の作業のルール（0章・11章。この CLAUDE.md のルールと同じ向き）
- 最初に今のコード・フォルダ・エディタを確かめ、資料だけで「できている」と決めつけない。今のクラス名・命名・設計を尊重する。
- 小さく実装 → ビルド → 動作確認。ファイルのパス・場所・理由を書く。実装済み・今回・将来を分ける。選択肢は推奨案と良い点・悪い点。
- 資料を受けて最初にすること：関係するフォルダ・クラス・AI の処理・エディタを調べ、「使える／広げる必要／無い／要確認」に分ける（特に A* / NavGrid、ImGui エディタ、Entity / Component、Serialization / Prefab との接続）。資料の構成と今のコードの差を整理し、最初の小さな作業を1つに絞って、変えるファイル・内容・テストのしかたを出す。了承を得てから実装する。

### 資料の決まっていないこと（13章。勝手に決めず、調べてから案を出す）
今の A* / NavGrid を広げるか NavMesh か、AI の設定を今の Serialization に入れるか独立した JSON アセットにするか、BT の動かし方（毎フレーム・一定間隔・イベント）、Utility のスコアの正規化・カーブ・同点の扱い、Perception の視線を今の Raycast にどうつなぐか、EQS の候補の作り方・Test・到達できるかの確認、エディタの Undo/Redo・コピー＆ペースト・複数の AI の選択をいつ作るか。

### 今のコードで関係しそうな物（2026-11-13 時点で分かっている所。着手するときに調べ直す）
- **Pathfinding**：`AI/EngineNavGrid`（A*。Play 中に毎フレーム作り直し、原点中心 60×60・セル 1m で固定。塞ぐのは NavObstacle だけ）。敵（`OpponentComponent`）と AI 仲間（`AllyComponent`）が使っている。デバッグ表示は NavGrid パネルと、敵の経路の線（`ViewportPanel`）。
- **AIController に当たる物**：`AllyComponent`（AI 仲間）と `OpponentComponent`（敵）。判断を直接 C++ で書いている。陣営は `Game/Team.h`。
- **Perception（Sight）の芽**：`AllyComponent` の「見えるか」（`CanSee`。`Game/WeaponTrace` の `TraceShot` で間に壁・味方がいないか調べる。距離だけで候補を選び、線は選んだ1体だけ）。敵は距離だけで狙っている（視野角・遮蔽は見ていない）。
- **Damage の芽**：敵は「HP が減った」でひるむ（`OpponentComponent`。攻撃者は記録していない）。
- **ノードエディタの土台**：Anim Graph のキャンバス（`AnimGraphCanvas` / `AnimGraphStateMachineView`。拡大縮小・ドラッグ・右クリックの追加・全体表示）と、アセットの保存（`AnimGraphSerializer`）。BT エディタに使い回せるかを調べる。
- **昔の Behavior Tree**：削除前のコミット `2df15d7` に `Source/AI/BehaviorTree.*`・`BehaviorNode.*`・`BehaviorStatus.h`・`BehaviorAction.h`・`BehaviorJudgment.h`・`EnemyBehaviors.*` がある（`git show 2df15d7:Source/AI/BehaviorTree.cpp`）。参考になるかは中身を見て判断する。

### この CLAUDE.md とぶつかる所（2026-11-16 にユーザーが決めた）
- **エディタの文字**：資料は「Editor の UI は英語が基本」だが、**AI Editor も日本語**（2章のとおり。ウィンドウ名・ID は英語）。
- **`.vcxproj`**：資料は「理由を説明せずに変えない」、1章は「変えない（ユーザーが VS で足す）」。**1章のほうに従う。**
- **ゲームのロードマップとの順番**：**0章のゲームの段階を先に進め、AI Editor はその後**。始めるときは資料の MVP（敵 AI）ではなく **AI 仲間（`AllyComponent`）から**。具体的にいつ始めるか（どの段階の後か）はまだ決めていない。
- 2026-11-16 の段階 0 の調査で分かったこと：Play 中に出てくる AI 仲間・敵は編集用の World にいないので Hierarchy で選べない（Debugger には Play 中の World から選ぶ一覧が要る）。昔の BT（`2df15d7`）は `owner` の生ポインタを持つので `World::Clone` と合わない。
- 始める時期は 2026-11-30 に決まった：段階 5 の後・段階 6 より先（0章のロードマップの段階 9 の行）。

### AI 仲間の判断を BT に移す計画（2026-11-30 にユーザーが決めた）
- **今の判断の形**：`AllyComponent::Update`（約 340 行）は「1つの行動を選ぶ」形ではなく、3つが同時に動いている。①どこへ動くか（起こしに行く ＞ ついて行く）②手で何をするか（起こす ＞ 回復 ＞ 撃つ、無ければタクティカルリロード。移動中も撃つ・回復する）③周りを調べる（狙う敵・回復の相手・起こしに行く相手を 0.3 秒ごとに選ぶ）。ほかに向く順番・地面と重力・アニメの値。
- **BT の形**（UE に合わせる）：
  ```
  Root（Service：狙う敵を選ぶ / 回復の相手を選ぶ / 起こしに行く相手を選ぶ・予約する）
  └ Selector
     ├ [Decorator: ReviveTarget がある]  Sequence: 近づく(1.2m) → 起こす
     └ SimpleParallel
          メイン：ついて行く（止まる・動き出す距離はタスクの中で今と同じ）
          後ろ ：Selector [回復の相手がいる→回復] / [敵がいる→撃つ] / タクティカルリロード
  ```
  - 向く順番は AllyComponent の「注目する相手」（UE の AIController の SetFocus。優先度つき）。地面・重力・アニメの値・HUD 用の値は AllyComponent に残す（Pawn / CharacterMovement の仕事）。HP 0 で BT を止め、戻ったら最初から（UE の StopLogic / RestartLogic）。
  - **木（アセット）は共用し、実行中の状態は AI ごとに持つ**（UE の Node Memory）。Entity は `EntityId` で持つ（`World::Clone` で壊れない。消えた相手は generation で無効になる）。
  - 予約（`ReserveRevive`）は 0.5 秒で切れるので、Service の間隔とは別に毎フレーム更新する。
  - 回復量を数える行（`ctx.flow->stats.ForRole(...).healing += ...`）は回復の Task にそのまま移す。HUD が使う取得の関数（`GetAmmo`・`GetHealFrom`・`IsIncapacitated` など）は名前も意味も変えない。
- **ユーザーが選んだこと**：
  - **持ち主**：`AllyComponent.*` と Ally の Task・Service は、移す間も移した後も **AI のセッション**。Role / Weapon / WeaponTrace / LifeState / Team / MatchStats はゲームのセッションのまま。段階 6 では、ゲームが「アビリティを使える・使う」関数をロールの Component に作り、AI が「いつ使うか」の Task を作る（0章「誰が操作するか ／ 何ができるか」と同じ分け方）。`OpponentComponent` は今までどおりゲーム。
  - **動かし方**：**UE 方式の簡易版**。動いている Task は毎フレーム進め、Service は決まった間隔。木を選び直すのは Task が終わったときと Decorator の条件が変わったときだけ（条件は今は毎フレーム調べる。値が変わったら知らせる仕組みは後で。結果は UE の Observer Abort と同じ）。
  - **保存**：エディタができるまでは木を C++ で組む。その後 `Data/AI/<名前>.bt.json`（`AnimGraphSerializer` と同じ cereal の JSON・版つき）。Scene が持つのはパスだけ（そのとき Scene の版を上げる。ほかのセッションとそろえる）。
  - **動きながら撃つ**：**SimpleParallel** ノードを作る（UE の BTComposite_SimpleParallel）。
- **順番**（12章の資料の順番から変えた所：Pathfinding の拡張は飛ばす（5-4c で足りている）、Perception は BT に移した後（今の `CanSee` が使える））。移し方は古い処理を少しずつ入れ替える Strangler Fig。どの段階でも動きは今と同じに保つ。
  | 段階 | 内容 | 確かめ方 | 状況 |
  |---|---|---|---|
  | AI-1 | `AI/Blackboard.h/.cpp`（新規。キーは最初に決めた番号で引く）。AllyComponent が今の判断の結果（Leader / Target / HealTarget / ReviveTarget）を Blackboard にも書く。Play 中に頭の上へ値を出す `Editor/AIDebugOverlay`（新規。キーで切り替え）＋ `ViewportPanel.cpp` に呼び出し1行 | 判断は変えない。表示の値が、撃っている相手・回復の線・起こしに行く相手と合う | 2026-11-30 に渡した（`Claude_deliver/AI-1`）。表は頭の上だと2人が重なるので画面の右上に出す形にした（UE の Gameplay Debugger と同じ）。F3 で切り替え、最初は消えている。**済み**（コミット `590fd8d`） |
  | AI-2 | BT の Runtime（Selector / Sequence / Decorator / Service / Task / SimpleParallel、Success / Failure / Running）。最初は今の Update をまるごと1つの Task に包む | 動きが今と同じ。表示に動いているノード | 2026-11-30 に渡した（`Claude_deliver/AI-2`）。`AI/BehaviorTree`（木と `BTInstance`。ノードの memory は AI ごと、木は共用）・`AI/BTNodes`・`AI/AllyBehavior`（木＝Root(Selector) → LegacyUpdate(Task)）。Blackboard のキーは木が持つ（`BlackboardTemplate`。UE の BlackboardData）。F3 の表に木と動いているノード。**済み**（コミット `00155e1`。AI-3 と一緒） |
  | AI-3 | 選ぶ処理3つを Service に | 同じ | 2026-11-30 に渡した（`Claude_deliver/AI-3`）。Root に Service 3つ（`AI/AllyServices`）、関数は `AI/AllyQueries` へ。Service の間隔は `searchInterval`（`BTInstance::ScheduleServiceTick`。UE5 の ScheduleNextTick）。相手が使えなくなったら Task が Blackboard から消して「すぐ選び直して」と頼む。違いは、選び直しが1フレーム（1/60 秒）遅れることだけ（決まった時間で動かした比較で確かめた。AI-4 で無くなった）。**済み**（コミット `00155e1`） |
  | AI-4 | 移動の枝（起こしに行く / ついて行く） | 同じ | 2026-11-30 に渡した（`Claude_deliver/AI-4`）。木は `Root (SimpleParallel)`：メイン＝`Move (Selector)`［`GoRevive`（[D] ReviveTarget が入っている、止め方 Both）／`Follow`］、後ろ＝`LegacyUpdate`（手）。**計画の「Selector の下に起こす Sequence」から変えた**：AI-2 までは起こしに駆け寄る間も撃つので、動く枝と手の枝を並べた。経路に沿って動くのは `AllyComponent::MoveAlongPath`（UE の PathFollowingComponent。経路は Task の memory に置けないので Pawn 側）。毎フレームの確かめ（戦闘不能・追う相手・相手がまだ使えるか）は木より先（`RefreshBlackboard`）へ移し、AI-3 の1フレームの遅れも無くなった。**決まった時間で動かした比較で、AI-2 と 4200 フレームまで記録が全部同じ** |
  | AI-5 | 手の枝（回復 / 撃つ / タクティカルリロード）。包んでいた Task が消える | Stage を自動で最後まで進め、成績が前と同じ（倒した数 20・ダメージ 2302・回復は Support だけ・CLEAR） | 2026-11-30 に渡した（`Claude_deliver/AI-5`。AI-4 の変更も含む）。後ろの枝は `Hands (Selector)`［[S] `WeaponUpkeep`（間隔 0＝毎フレーム）、`Revive` / `Heal` / `Shoot`（それぞれ Blackboard の Decorator）］。手の Task は1フレームの仕事をしてすぐ終わる（毎フレーム優先度を選び直す。AI-2 までの if / else と同じ）。`LegacyUpdate` は消えた。地面と重力は `MoveAlongPath` の最後（`StepLocomotion`）。戦闘不能の間は木を止める（`BTInstance::Stop`。UE の StopLogic）。**決まった時間で動かした比較で、AI-2 と 4200 フレームまで記録が全部同じ（チームの成績も：Tank 倒した数 5・ダメージ 432、Support ダメージ 68・回復 170）**。Stage を最後まで進めた成績の確認（倒した数 20・ダメージ 2302）は、自動で進める道具が無いので未確認 |
  | AI-6 | 保存の形とノードの種類を名前から作る表 | 保存・読み直しで同じ木 | 2026-11-30 に渡した（`Claude_deliver/AI-6`。AI-4・AI-5 の変更も含む）。`Data/AI/Ally.bt.json`（版 1）を `Serialization/BehaviorTreeSerializer` で読み書き。設定値は各ノードの `VisitProperties(BTPropertyVisitor&)`（UE の UPROPERTY の小さい版。保存・読み込み・AI-7 のエディタが同じ一覧を使う）。種類は `BTNodeRegistry`（基本は自動、AI 仲間は `RegisterAllyBTNodes`）。読めないときは VS の「出力」に `[BT]` と理由を出して C++ の木（`BuildDefaultAllyTree`）を使う。「すぐ選び直して」の Service は種類の名前で探す（`AllySearch`。木の中の順番に頼らない）。確かめたこと：保存 → 読み込み → 保存で同じ JSON、壊れたファイル 12 種類がそれぞれ場所つきのエラーになる、ファイルの木で動かして AI-2 と 4200 フレームまで記録が全部同じ（ファイルから読んだことはノードの名前を変えて確かめた）。**Scene に木のパスを持たせる（Scene の版を上げる）のは AI-7c で**。**済み**（コミット `16cc208`。`Data/AI/Ally.bt.json` も） |
  | AI-7a | BT のエディタ（見る）：共通のキャンバス `Editor/NodeCanvas`（新規。パン・ホイールの拡大縮小・方眼・文字の拡大）、「Behavior Tree」ウィンドウ（ウィンドウ名は英語）で `Data/AI/*.bt.json` を開いて箱と線で描く（位置がファイルに無ければ自動で並べる）、選んだノードの設定を右に（読むだけ）、**Play 中に AI 仲間を選ぶと、動いているノードを光らせる**。`Engine.cpp` に呼び出し1行 | ファイルの木が描ける。Play 中に動いている枝が光る | 2026-11-30 に渡した（`Claude_deliver/AI-7a`）。ウィンドウ「Behavior Tree」（最初は浮いた 1280×720。好きな所にドッキング）。箱は今は自動で並べる（上から下、子は左から実行の順。左上の丸が順番。青＝Decorator、緑＝Service）。Play 中は「表示」で AI 仲間を選ぶと、動いている枝が黄色、各ノードの最後の結果、Service の次までの秒数、右に Blackboard の今の値。戦闘不能の間は「木は止まっています」。`BehaviorTree::SourcePath()`（読んだファイル）を足した。`Engine.cpp` に include と呼び出しの2行。確かめたこと：Support を見て、Tank が倒れた直後に GoRevive が黄色・Follow が ABORTED・Revive が SUCCESS・ReviveTarget = Ally (Tank) になる画面。**済み**（コミット `fb43ab0`） |
  | AI-7b-1 | BT のエディタ（直す 1）：箱をドラッグで動かす（**位置はファイルに保存＝ファイルの版 2**。子の順番は左右の位置で決まる＝UE と同じ。離したときに兄弟を並べ替える）、「保存」「元に戻す」「やり直す」（JSON の写し。100 回まで）「自動で並べる」、保存していない変更の「*」と、ほかのファイルを開く前の確かめ | エディタで直した位置と順番が保存され、次の Play の木に入る | 2026-12-01 に渡した（`Claude_deliver/AI-7b-1`）。開いているファイルは `Editor/BTEditorDocument`（新規。ImGui を使わない。UE のアセットエディタ＋Transaction）。`BTNode` に箱の位置（`SetEditorPos` など）と `SortChildrenByEditorX`、`BehaviorTree::EditNodeAt`。ショートカット（Ctrl+Z など）は、エディタ全体の Undo（`HandleShortcuts`）とぶつかるので付けず、ボタンだけ。確かめたこと：ゲームの外のテスト 18 件（版 1 が読める、位置の往復、並べ替え、元に戻す・やり直す・保存・開き直し、履歴 100 回）と AI-6 の 23 件、画面で「Heal を Revive の左へ → 順番が入れかわる・* が付く → 元に戻す → Shoot を下へ → 保存 → Play の木が保存した位置で出る」。**済み**（コミット `ec6627a`。※ このとき `Data/AI/Ally.bt.json` の Hands の順番が Heal → Revive → Shoot に変わったままコミットされた。前は Revive → Heal → Shoot。2026-12-01 にユーザーが **Heal を先のまま残す**と決めた。ただし C++ の既定の木 `BuildDefaultAllyTree`（ファイルが読めないときの代わり）と `AllyBehavior.h` の説明は、まだ Revive が先） |
  | AI-7b-2 | BT のエディタ（直す 2）：設定値の編集（`VisitProperties` の ImGui 版）、名前、右クリックでノード・Decorator・Service の追加と削除（一覧は `BTNodeRegistry`）、Blackboard のキー、読めないときのエラーの表示。`BehaviorTreeEditor.cpp`（約 690 行）が 900 行を超えないよう、右の欄を別のファイルに分ける | エディタで直した木がゲームで動く | 2026-12-01 に渡した（`Claude_deliver/AI-7b-2`。12 ファイル、新規は `Editor/BehaviorTreeEditorInternal.h`・`Editor/BTEditorDetails.cpp`）。右の欄（`BTEditorDetails.cpp`）：名前・設定値（ドラッグ中は1回の変更にまとめる）・Decorator の止め方と反対・Service の間隔、上へ／下へ／消す、「+ Decorator」「+ Service」「+ 子ノード」。何も選んでいなければ Blackboard のキーを足す・名前・型・消す（使っているキーは消せない・型も変えられない。名前を変えると使っている設定も付いてくる）。キャンバス：箱を右クリックで足す／消す、何も無い所の右クリックで空の木に根を作る、Delete キーで消す（子も一緒に）。足したノードの位置は親の子のいちばん右（＝最後の子）。木の形を変える操作は次のフレームの初めに行う（`PanelState::pending`。描いている途中で形を変えない）。**作りかけの木**（根が無い・SimpleParallel の子が足りない・キーが空）もエディタでは持てるが、保存は断る（上の行に赤で理由。キーが空の箱は赤い枠）。確かめ方は「保存する形にして、ゲームと同じ読み方で読めるか」＋ AI 仲間の木なら `CheckAllyTree`。そのため `BehaviorTreeFromJson` / `LoadBehaviorTree` に `allowIncomplete`（既定 false。エディタだけ true）。`BTEditorDocument` に `AddNode / DeleteNode / AddDecorator / AddService / Remove・Move〜 / AddKey / RenameKey / SetKeyType / RemoveKey / IsValid / Problem`、`Blackboard` に `RenameKey / SetKeyType / RemoveKey`、`BTNode` に Decorator・Service を消す・並べ替える関数と `EditChildAt`。確かめたこと：ゲームの外のテスト 46 件（新しい操作）と 7b-1 の 18 件・AI-6 の 23 件、Debug と Release のビルド、画面で「Hands を選ぶ → 右クリックのメニュー → Wait を足す（Decorator・Service 付き。キーは最初に使える物が入る）→ Move に SimpleParallel を足すと『作りかけ』で保存が押せない → 元に戻す → 使っているキー Leader を消そうとすると断られる・NewKey を足す」と、Play 中の動いている木（見るだけ）。手でクリックして直す操作は未確認（画面の確かめは仮のコードで操作した）。**済み**（コミット `6dde4b7`） |
  | AI-7c | AI ごとに木のファイルを選ぶ：`AllyComponent` に木のパス（既定 `Ally`）、Inspector の Ally の欄で選ぶ、**Scene の版 29 → 30**（上げる前に今の値を確かめ、上げたらすぐコミット。`InspectorPanel.cpp`・`StageSerializer.cpp` は共通のファイルなので、ほかのセッションと同時に触らない）。木はパスごとに1つ読んで共用 | 2つの AI が別の木で動く。保存・読み直しで残る | 2026-12-01 に渡した（`Claude_deliver/AI-7c`。11 ファイル）。**ロールごとの木**（ユーザーが選んだ）：AI 仲間は同じ Prefab から PartySetup が作るので、`AllyComponent` に `behaviorTree`（既定の木。`"Ally"`）と `roleTrees[3]`（Tank / DPS / Support。空なら既定の木）を持たせ、**ロールは PartySetup が `AssignRole(role)` で渡す**（`PartySetupComponent.cpp` に1行。ゲームのセッションのファイルだが、ユーザーの指示で AI のセッションが直した）。使う木は `TreeName()`。保存は版 30（`alTree, alTreeTank, alTreeDPS, alTreeSupport`）。Inspector の Ally の欄に「判断の木」4つ（一覧は Data/AI の *.bt.json、「開く」で Behavior Tree ウィンドウに開く。欄の部品は `BehaviorTreeFileField`＝`BehaviorTreeEditor.cpp`。Inspector は 882 行）。`GetAllyBehaviorTree(名前)` はパスごとに1つ読んで共用し、**ファイルの保存時刻が変わっていれば読み直す**（AI-7b-1 までは1回読んだら起動し直すまで読み直さなかったので、エディタで保存しても次の Play に入らないことがあった）。読めない木は C++ の既定の木（1つを共用）。BT エディタに「別名で保存」（`BTEditorDocument::SaveAs`。名前は英数字と _ -、同じ名前のファイルがあれば断る）。CheckAllyTree をかけるのは Ally のノードを使う木（`UsesAllyNodes`。ファイルの名前では決めない）。C++ の既定の木も Heal → Revive → Shoot にそろえた。確かめたこと：仮のコードで、Prefab に保存・読み直して4つが残る、版 29 の Ally.prefab は既定の木 `Ally`・ロールの木は空、`TreeName` がロールで変わる、同じファイルは同じ木・ファイルを変えると読み直す・無いファイルは既定の木、Play で Tank は `Ally.bt.json`・Support は別のファイルの木で動く、Inspector の画面。Debug と Release のビルド、ゲームの外のテスト（46・18・23 件）。手で Inspector から選んで Prefab に反映する操作は未確認 |
  | AI-8a | Perception の視覚（Sight）と F3 の表示。**動きは変えない**：`Components/AIPerceptionComponent.h/.cpp`（新規。UE の AIPerceptionComponent。自分の Update は持たず、持ち主の AllyComponent が木より先に `Tick` を呼ぶ。無ければ AllyComponent が Play の始めに付ける＝UE で AIController が自分の PerceptionComponent を作るのと同じ）。知っている相手の一覧（相手・最後に知った位置・今見えているか・どの感覚か・知ってからの時間）。視覚：見える距離・見失う距離・視野の角度（体の向き）・近くは向きに関係なく気づく距離・覚えておく時間。線（`CanSee`）は間隔ごと・1回に本数の上限（UE の MaxTracesPerTick）。F3 の表示に視野の扇・知っている相手への線（緑＝見えている、黄＝覚えているだけ。最後に知った位置に印） | 決まった時間で動かした比較で、記録が前と全部同じ。F3 で視野と知っている敵が出る | 2026-12-08 に渡した（`Claude_deliver/AI-8a`）。**この段階から、渡し方を「読みながらコピペできる手順書」に変えた**（ユーザーの希望。就職作品なのでコードを理解して貼る）：`AI-8a_手順.md` に、新規2ファイルの全文と、`AllyComponent.cpp`（include 1行＋`Update` の `RefreshBlackboard(ctx);` の前に7行）・`AIDebugOverlay.cpp`（include 1行・表示の関数3つ・呼び出し2か所）の貼る場所と前後の行、それぞれの説明。確かめたこと：Debug と Release のビルド、1フレーム 1/60 秒に固定してロボットに自動で合図し Stage を 6000 フレーム進めた記録（200 回）が変更の前後で全部同じ（2回動かして毎回同じになることも確認）、200 回中 44 回で敵が「見えている」・15 回で「覚えているだけ」、F3 の表に Perception の行が出る画面。足元の扇と線の見た目は未確認（画面の Viewport が狭く表に隠れていた）。※ 作業用の複製は Temp の下だとファイルが消えるので `C:\Users\2240192\ClaudeScratch\` に移した。**コミット `f3ecc4d` は新規2ファイルだけ**（手順の 3 `AllyComponent.cpp`・4 `AIDebugOverlay.cpp` が入っていないので、Tick が呼ばれず F3 にも出ない。2026-12-11 にユーザーへ伝えた） |
  | AI-8b | 聞く（Hearing）・攻撃された（Damage）：`AI/AIStimulus.h/.cpp`（新規。UE の ReportNoiseEvent / ReportDamageEvent。World ごとの小さな輪のバッファに番号つきでためる。毎フレームの掃除は要らない）。**ゲームのセッションのファイルに1行ずつ**（ユーザーの指示で AI のセッションが足す。11章で知らせる）：`Game/Weapon.cpp` の `FireWeapon`（銃声。撃った人の位置と、当たった敵＝「何について」の音。味方の銃声で、撃たれている敵に気づく）、`Components/OpponentComponent.cpp` の攻撃（攻撃された＝攻撃した敵に気づく）。F3 に音の輪 | 撃つと近くの AI 仲間が、撃たれた敵を知る。殴られると、殴った敵を知る（後ろにいても） | 2026-12-11 に渡した（`Claude_deliver/AI-8b`。手順書＋新規2ファイル）。出来事は 64 個の輪のバッファ（アプリに1つ。World のアドレスで分ける）、AI は「最後に読んだ番号」より後だけを読む（初めて・戦闘不能の後は今の最新から）。`AIPerceptionComponent` に `hearingRange`（30m × 音の大きさ）・`useHearing`・`useDamage`、毎フレーム `ReadStimuli`（視覚の 0.2 秒の間引きより前）、知るのは狙える敵だけ・見えている相手は上書きしない（`KnowIfEnemy`）。音は壁でさえぎらない。F3 に紫の輪（1 秒）、表の行は SEEN / HEARD（紫）/ HIT BY（赤）/ MEMORY（黄）。確かめたこと：Debug と Release のビルド、6000 フレームの記録が前と全部同じ、音で知る 26 / 200 回、AI 仲間が撃たない試しで殴った敵を知る 44 / 200 回。ユーザーが貼ってビルドが通り、紫の輪が出ることを確かめた（2026-12-11）。※ 最初の手順書は行番号で場所を書いたので、前の手順で足した行の分ずれて `LastEye()` が消えた。**これからの渡し方**：場所は実際の行のコードで示す。変更の多い所は関数・ブロックごとの .txt（中身はコードだけ）にして `Claude_deliver/<ステップ>/paste/` に置き、どこに貼るか・説明はチャットに書く。1〜2行の変更はチャットに直接 |
  | AI-8c | 狙う敵を Perception から選ぶ（**動きが変わる**。ユーザーが選んだ「知った敵だけ狙う」）：`FindTarget` の候補を「知っている敵」に。見えるか（`CanSee`）は今までどおり撃つ前にも調べる。`AllyComponent` に切り替え（`usePerception`。オフで前の選び方）。止まっていて敵がいないときは、最後に音・攻撃を知った位置を向く | Stage を最後まで遊んで CLEAR できる。後ろの敵には、近い・音・攻撃で気づく。切り替えをオフにすると前と同じ記録 | 2026-12-11 に渡した（`Claude_deliver/AI-8c`。.txt 5つ＋チャットの手順）。`allyai::FindNearestKnownEnemy`（知っている敵の一覧から、今の位置でいちばん近い敵）、狙う敵の Service は `usePerception` なら知っている敵だけから選び、忘れた敵（見えないまま 5 秒）は今の敵から外す。止まっている間に向く順番は 回復の相手 → 狙う敵 → **知っているが見えていない敵の最後の位置**（`AIPerceptionComponent::NewestUnseen`。音・攻撃・見失った敵。振り向いて目で確かめる）→ プレイヤー。`usePerception` は保存しない（AI-8d）。確かめたこと：Debug と Release のビルド、切り替えオフで AI-8b と 6000 フレームの記録が全部同じ、Stage を最後まで自動で進めて**オンでも CLEAR**（ボス撃破・4/4）。オンは前より弱くなった：クリアまで 8176 フレーム（オフ 6457。約 1.27 倍）、HP が減っている記録 128 / 273（オフ 10 / 216）、いちばん低い HP 23.8（オフ 35）、ダウンは無し。強さは AI-8d で Inspector から視野の角度・近くで気づく距離などを直して合わせる |
  | AI-8d | 保存と Inspector：`AIPerceptionComponent` の値を Inspector で直して保存する（**Scene の版 30 → 31**。共通のファイルなので、ほかのセッションと同時に触らない）。`InspectorPanel.cpp` は 882 行なので、欄の中身は AI の側のファイルに置いて Inspector からは呼ぶだけ（AI-7c の `BehaviorTreeFileField` と同じ形） | 値を直して Prefab に反映 → 次の Play で効く。保存・読み直しで残る | 2026-12-11 に渡した（`Claude_deliver/AI-8d`。新規 `Editor/AIPerceptionInspector.h/.cpp`＋.txt 5つ＋チャットの手順）。Inspector：AIPerception の欄（見出しと削除は `InspectorPanel.cpp`、中身は `DrawAIPerceptionFields`）、「+ コンポーネントを追加」に1行、Ally の欄に「知った敵だけ撃つ」。`InspectorPanel.cpp` は 897 行になった（次に足すときは分ける）。保存は版 31。確かめたこと：Debug と Release のビルド、版 30 の Ally.prefab が読める（知った敵だけ撃つ＝オン・AIPerception 無し）、値を変えて Prefab に保存 → 読み直して 11 項目すべて残る（ファイルは版 31）、欄の文字がすべてフォントにある（「狙」が無かったので「撃つ」に言い換えた）。Inspector の画面の見た目・Prefab に反映して Play で効くかは、手では未確認 |
  | AI-9a | Utility AI の仕組み（**動きは変えない**）：`AI/UtilityAI.h/.cpp`（新規。点数のカーブ＝直線・べき・ロジスティック・段差、入力の正規化、掛け算＋補正の式）、BT のノード `UtilitySelector`（子の点数を毎回比べ、いちばん高い子を動かす。同点は左の子。今の子は少しの差では替えない）と Decorator `UtilityScore`（入力1つ＋カーブ。条件としてはいつも通す）。`BTNodeRegistry` に登録（ファイルの版は変えない。設定は `VisitProperties` なので、エディタの右の欄・保存はそのまま使える）。`Data/AI/Ally.bt.json` の `Hands` を UtilitySelector に替え、**今の順番（回復 → 起こす → 撃つ）と同じ結果になる点数**を入れる | 決まった時間で動かした比較で、記録が前と全部同じ | 2026-12-11 に渡した（`Claude_deliver/AI-9a`。新規 `AI/UtilityAI.h/.cpp`＋`Ally.bt.json_Hands.txt`＋チャットの手順）。UtilitySelector：子の点数を毎フレーム出し、高い順に Selector と同じく試す（Failure なら次に高い子、点数 0 の子は試さない、同点は左、子は 16 個まで＝配列を確保しない）。子が Running の間は、ほかの子が `switchMargin`（既定 0.1）より高くなったときだけ乗り換える。UtilityScore：入力 `Constant / KeyValue / DistanceToKey / HealthOfKey / SelfHealth` → `rangeMin〜rangeMax` で 0〜1 → カーブ `Linear / Power / Logistic / Step`（`slope, exponent, shiftX, shiftY`）。キーは入力がキーを使うときだけファイルに書く。子の点数は UtilityScore を全部掛けて補正（`UtilityCompensate`）。登録は `RegisterBuiltinBTNodes` から `RegisterUtilityBTNodes`。`Ally.bt.json` の `Hands` は UtilitySelector、子に `BaseScore`（Constant。Heal 0.9・Revive 0.6・Shoot 0.3）。**C++ の既定の木（`BuildDefaultAllyTree`）は Selector のまま**（ファイルが読めないときだけ使う。動きは同じ）。確かめたこと：Debug と Release のビルド、ゲームの外のテスト 36 件（点数の順・同点・0 点・乗り換え・カーブ・入力・17 個の子を断る・ファイルを読んで保存すると同じ JSON・CheckAllyTree）、6000 フレームの記録と、Stage を最後まで進めた記録（CLEAR まで 273 行。回復あり）が AI-8c と全部同じ、画面の文字がフォントにある。※ このとき、**コミット `089f4ef` の AI-8c の `FindTarget` に最後の1行（`ctx.blackboard.SetEntity(targetKey, ...)`）が無い**ことが分かった（AI 仲間が敵を選ばず撃たない。F3 で SEEN なのに TargetActor が `-`）。AI-9a の手順の最初に足してもらう |
  | AI-9b | 点数を見る：BT エディタの右の欄にカーブの絵、Play 中は子ごとの点数を箱の横に、F3 の BT の行にも点数 | Play 中に点数が変わるのが見える | 2026-12-11 に渡した（`Claude_deliver/AI-9b/paste` の .txt 9つ＋チャットの手順。**動きは変えない**）。点数は UtilitySelector の memory（AI ごと）に残す（`Scores`：出したときの `TickCount`・使った子・子の点数 16 個・子ごとに UtilityScore 4 つまでの「0〜1 にした入力」。UE の BT デバッガが Node Memory を読むのと同じ）。読むのは `BTInstance::NodeMemoryForDebug`（`BehaviorTree.h` に1行）と、表示の入口 `UtilityChildScore` / `UtilityFactorInput`（`UtilityAI.cpp`。親の UtilitySelector は木を一回り探す。別の木の BTInstance は読まない）。ファイルの木（Play 中でない）では、材料が全部 Constant の子だけ点数を計算して灰色で出す。表示：キャンバスの箱の上の右に点数と棒（使った子は黄色、木が止まっている間は薄く）、右の欄に「点数：0.90（使った）」、UtilitySelector を選ぶと子の点数の棒、UtilityScore の欄の下にカーブの絵（横＝0〜1 にした入力、下に rangeMin / rangeMax、縦＝点数。Play 中は今の入力に黄色の点）、F3 の表の子の行に `0.90*  SUCCESS`（`*` が使った子）と UtilityScore の行に `入力 -> 点数`。`ScoreChild` に入力を受け取る引数（省略できる）、`UtilityScore::Input01`・`ConstantScore`、`UtilitySelector::ConstantScore`・`LastScores`・`SwitchMargin` を足した。確かめたこと：Debug と Release のビルド、ゲームの外のテスト 21 件（AI-9a の 36 件も）、6000 フレームの記録と Stage を最後まで進めた記録（CLEAR・273 行）が AI-9a と全部同じ、画面（Support を見て Hands を選ぶと Heal 0.90 黄・Revive 0.60・Shoot 0.30、Heal のカーブに点、F3 の表）、新しい字 57 字がフォントにある。手で操作した確認はまだ |
  | AI-9c | 手の判断を賢くする（**動きが変わる**）。3つに分ける：**9c-1**（C++。動きは変えない）UtilitySelector が「前のフレームに使った子」にも `switchMargin` を足す（手の Task は1フレームで終わるので、Running の間だけの乗り換えの差が効かず、点数が近いと毎フレーム回復と撃つが入れかわるため。IAUS の momentum）。`AllyWeaponUpkeep` が Blackboard に弾の割合 `AmmoRatio` と狙う敵までの距離 `EnemyDistance`（敵がいなければ大きい値）を書く設定（キーが空なら書かない）と、今のタクティカルリロードを切る設定（既定はオン）。新しい Task `AllyReload`（まだ木には入れない）→ **9c-2**（ユーザーが BT エディタで入れる）Heal・Revive・Shoot の点数 → **9c-3**（ユーザーが BT エディタで入れる）キー2つ・Reload の子・タクティカルリロードを切る。確かめ方：Stage を最後まで自動で進めて、クリアまでの時間・いちばん低い HP・ダウンの数・起こすまでの時間・回復量を AI-9b と比べる＋場面ごとのテスト | Stage を最後まで遊んで CLEAR。前より倒れにくい | 9c-1 は 2026-12-14 に渡した（`Claude_deliver/AI-9c-1/paste` の .txt 5つ＋チャットの手順）。`UtilitySelector`：1つ前の Tick に使った子だけ、順番を決めるときに `switchMargin` を足す（表示の点数は足す前。点数 0 の子には足さない。`InitMemory` で点数を消さず、`Scores::tick` がちょうど1つ前のときだけ使うので、別の枝が動いた後・木が止まった後は足さない）。`AllyWeaponUpkeep` の設定：`tacticalReload`（既定オン）、`writeKeys`（既定オフ。オンのときだけ `ammoKey`・`enemyDistanceKey` の Float のキー2つを見せる。敵がいなければ 99 m）。計画の「キーが空なら書かない」から変えた（空のキーは読み込みのエラーになるため）。`BTTask_AllyReload`：始めたフレームだけ Success、リロード中・満タンは Failure（詰め替え中も回復・起こすはできる）。`Ally.bt.json` と C++ の既定の木は変えていない。確かめたこと：Debug と Release のビルド、ゲームの外のテスト 85 件、6000 フレームの記録と Stage を最後まで進めた記録（CLEAR・273 行）が AI-9b と全部同じ。エディタの画面で新しい設定・Task を手で触る確認はまだ。9c-1 は **済み**（コミット `9ac5dfc`）。**9c-2 は 2026-12-14 に渡した**（`Claude_deliver/AI-9c-2/paste`＋チャットの手順。C++ は済み＝コミット `9f0eb93`、点数はユーザーが BT エディタで入力して値を確認済み。C++ の小さい変更＋BT エディタで入れる点数）。C++：`HealTarget` を「回復したい相手（候補）」の意味にし、回復の線・アニメの `Heal`・`IsHealing()` は、そのフレームに本当に回復したとき（`healingThisFrame`）だけにした。`FindHealTarget` に `whileReviving`（既定オフ＝今までどおり、起こす相手がいる間は選ばない）。**計画のときの見落とし**：起こす相手が決まると `FindHealTarget` と `RefreshBlackboard` が `HealTarget` を消すので、「ダウンした味方の横でも回復を続ける」は前から起きない（①はもう満たしていた）。点数の値：Heal＝HealthOfKey(HealTarget) 0〜0.65・slope −0.4・shiftY 0.9、Revive＝0.8、Shoot＝DistanceToKey(TargetActor) 2〜6 m・slope −0.4・shiftY 0.6、`whileReviving` オン。C++ だけ（点数は前のまま）なら Stage を最後まで進めた記録が AI-9b と全部同じ。点数は敵の HP・攻撃力を変えた 21 通りの自動プレイで比べた（クリア・ダウンの数）：前の値 4・61、渡した値 4・60（差は誤差の範囲）、強く撃つ案（3〜8 m・0.7）1・76 で悪い。**今の敵の数値では「近い敵を撃つ」で強くはならない**（段階 7・8 で敵とロールの値が決まったら見直す）。Tank の木も `Ally` にそろえる（`Ally.prefab.json` の `alTreeTank` を空に。記録は同じ）。9c-2 は済み（点数はコミット `83f4d09`。Play の確認はユーザー）。**9c-3 は 2026-12-14 に手順を渡した**（C++ の変更なし。ユーザーが BT エディタで入力し、値が表のとおりなのを確認済み。コミット `7887665`）：キー `AmmoRatio`・`EnemyDistance`（Float）、WeaponUpkeep の `tacticalReload` オフ・`writeKeys` オン、Hands の子に `Reload`（AllyReload）＝`AmmoLow`（KeyValue AmmoRatio 0.25〜0.65・slope −1・shiftY 1）×`EnemyFar`（KeyValue EnemyDistance 6〜25 m・slope 0.8・shiftY 0）。想定：敵がいなければ残り 7 発以下で詰め替え、敵が 15 m 以上なら 5 発以下、12 m なら 4 発以下、約 11 m より近ければ撃ち切るまで撃つ。確かめたこと：同じ値の木で Stage を 1 回動かし、敵がいないとき残り 7・4・3 発で詰め替え、近い敵には 0 発まで撃った。制限：狙う敵がいない＝99 m なので、見失った敵が近くにいても詰め替える。回復中に詰め替えを始めると回復が 1 フレームだけ休む |
  | AI-9d | AI 仲間が重ならない・重なっても撃てるようにする（ユーザーが Play で気づいた。AI-10 より先に直す。**動きが変わる**） | 止まっている AI 仲間が体 1 つ分ほど離れて立つ。重なりのせいで撃たないことが無い | 2026-12-14 に渡した（`Claude_deliver/AI-9d/paste` の .txt 2つ＋チャットの手順）。原因：重なると撃つ位置が味方のヒットボックスの中に入り、`RaySphere` は始まりが内側でも当たりを返すので、弾が出た瞬間に味方で止まる → `CanSee` が「見えない」→ その敵を 1 秒候補から外す、の繰り返し。①`AllyComponent::SeparateFromFriends`（Separation。`StepLocomotion` の中で、地面を調べる前に呼ぶ）：AI 仲間・プレイヤーの中心から 0.9 m（`kPersonalSpace`）より近ければ、3 m/s まで（`kSeparationSpeed`）で離れる。AI 同士は半分ずつ、プレイヤーは押さない。ダウンした味方からは離れない、NavGrid の塞がったマスへは出ない。②`TraceShot`：撃つ位置が**味方の**ヒットボックスの中なら、その味方だけ素通り（離れた味方で弾が止まるのは今までどおり）。確かめたこと：Debug と Release のビルド、起動は 2 回（小さなテスト 13 件、Stage を自動で進めて毎回 2 人を同じ場所に重ねても数フレームで離れた）。3 体目の `Ally`（Scene に残っていたテスト用）を除いた AI 2 人では、プレイヤーが撃たない自動プレイだとボスで負けた（前の記録は AI 3 人だったので比べられない。難しさは段階 8 で見る）。制限：1 列に並ぶと後ろの AI は前の味方が邪魔で撃たない（横へ動いて撃つ場所を探すのは AI-10）。敵どうしの重なりはそのまま。**済み**（コミット `7887665`。貼った中身は渡したコードと同じで、Debug と Release のビルドも通る。Play での見た目はユーザーの確認待ち。Stage の Scene に置いたテスト用の `Ally` は、このコミットの時点でまだ残っている） |
  | AI-10 | EQS（候補の場所を作って点数を付け、いちばん良い所を選ぶ） | | |
  | AI-11 | AI Debugger（BT・Utility・Perception・経路・EQS をまとめて見る） | | |
  - AI-9c で決めたこと（2026-12-11。ユーザーが選んだ）：賢くするのは①**届くなら回復より起こす**（今は回復の相手がいると、ダウンした味方の横でも回復を続けて起こすのが進まない。ただし回復の相手の HP がとても低いときは回復）②**敵が近いと Support も回復より撃つ**③**リロードも点数で選ぶ**（弾の割合と敵の距離。敵が遠いうちに詰め替える）。「HP が低いほど回復を急ぐ」だけの案は選ばなかった（ただし ①②の比べ方に回復の相手の HP は使う）。点数の値は**ユーザーが BT エディタで入れる**（値の表と手順を渡す。AI-9b のカーブの絵を見ながら）
  - AI-9 で決めたこと（2026-12-11。ユーザーが4つともおすすめを選んだ）：①Utility は **BT のノード**（`UtilitySelector` と、子に付ける点数の Decorator。UE のコミュニティの BTUtility プラグインと同じ形。今の BT エディタ・保存・F3 がそのまま使える）②最初に点数で決めさせるのは**手（撃つ・回復・起こす・リロード）**③最初の一歩は**今と同じ動きを点数で再現**（Strangler Fig。AI-9c で賢くする）④点数のまとめ方は**掛け算＋補正**（Dave Mark の Infinite Axis Utility System。どれか1つが 0 ならその行動はしない。条件の数で点数が下がりすぎないよう `1 − 1/n` で補正）
  - AI-8 で決めたこと（2026-12-07。ユーザーが3つともおすすめを選んだ）：①AI 仲間は**知った敵だけ狙う**（見えた・聞こえた・攻撃された。切り替えの設定で前の選び方にも戻せる）②音と攻撃を伝える1行は **AI のセッションがゲームのファイルに足す**（11章で知らせる）③設定は**新しい `AIPerceptionComponent`**（あとで敵にも付けられる。保存は Scene の版 31）。初めの値の案：見える 30m・見失う 35m・視野 140°（正面から左右 70°）・向きに関係なく気づく 3m・覚えておく 5 秒・調べる間隔 0.2 秒・線は 1 回 4 本まで・銃声が聞こえる 30m。敵（`OpponentComponent`）の Perception は今回は作らない（ゲームのセッションの部品）
  - AI-7 で決めたこと（2026-11-30。ユーザーが選んだ）：箱の位置は**手で置いて保存**（ファイルの版 2）。キャンバスは**共通の部品を新しく作る**（`Editor/NodeCanvas`。Anim Graph の内部 `AnimGraphPanelInternal.h` は Animation のセッションの物で、ほかのファイルから使わない約束なので触らない。Anim Graph を NodeCanvas へ移すかは、あとで Animation のセッションに任せる＝11章の引き継ぎ）。Play 中の表示は **AI-7a** で作る。AI ごとの木のパスは **AI-7c** で作る（Scene の版を上げる）
