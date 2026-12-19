# 引き継ぎ（ノートPC → 家のデスクトップPC。2026-12-19）

デスクトップで最初に作る「メインのセッション」が読むための説明です。
細かい決まりと、ここまでの作業の記録は **CLAUDE.md** にすべてあります。この文書は「今どこまで済んで、何が途中で、次に何をするか」と「セッションの分け方」をまとめたものです。

---

## 1. メインのセッションに最初に送る文（そのまま貼る）

```
このリポジトリの HANDOFF.md と CLAUDE.md を全部読んでください。
あなたはこのプロジェクトの「メインのセッション」です。ここから分野ごとのセッション（ゲーム・AI・Shader・PostProcess・Animation・当たり判定・エフェクトなど）を fork して作ります。
メインの役割は、HANDOFF.md の 5 章のとおりです（全体の順番・CLAUDE.md・引き継ぎの表・保存の版の割り当てを管理する。コードは書かない）。
まず HANDOFF.md の 2 章「途中の物」と 6 章「最初にすること」を確かめて、今の状態を報告してください。
HANDOFF.md の 7 章の「作業のルール」は、ノートPCのメモリに入っていた物です。このPCのメモリにも入れてください。
```

---

## 2. ノートPCでの最後の状態（2026-12-19）

- リポジトリ：`https://github.com/Panamoko/Work.git`、ブランチ `main`。最後のコミットは **`1a5a4c1`「Metroに変える」**（2026-12-15）。
- 外部ライブラリ（`External/`）・モデル（`Metro_light.glb` 42MB・`Train_light.glb` も）・空の DDS はすべて Git に入っている。

### 途中の物（コミットされていない・壊れている物がある）

| 物 | 状態 | どうするか |
|---|---|---|
| **NAV-0**（経路探索の共通の入口。AI のセッション） | 貼ってあるがコミットされていない。**このままではビルドが通らない**（下の2点） | 直してビルドしてからコミットする |
| ┗ `Source/Engine/Game/GameContext.h` | `EngineNavGrid* nav = nullptr;` が残り、その下の **`GameFlow* flow = nullptr;` の行が消えて**、`NavigationData* nav` に置き換わっている（`nav` が2つ、`flow` が無い） | 構造体の中の最後の2行を、次の2行にする（`EngineNavGrid* nav` の行は消す）：<br>`NavigationData* nav = nullptr;   // 経路探索（NAV-0 から共通の入口。中身は今は EngineNavGrid）`<br>`GameFlow* flow = nullptr;   // ★Scene遷移・結果` |
| ┗ `Source/Engine/AI/NavigationData.h`（新規） | UTF-8 の **BOM なし**で保存されている。MSVC が Shift-JIS として読み、日本語のコメントで行が壊れてビルドエラーになる | VS で開いて「名前を付けて保存 → 上書き保存の▼ → エンコード付きで保存 → **Unicode (UTF-8 シグネチャ付き)**」 |
| ┗ ほか（`EngineNavGrid.h/.cpp`・`AllyComponent.cpp`・`Game.vcxproj`） | 渡したとおりに入っている | そのまま |
| **メトロ-2・メトロ-3**（Metro の Stage。ゲームのセッション） | 作って渡した `Metro.json`（NavBounds・案内ロボット・道 16 点・止まる場所 4・Spawner 4）が**まだリポジトリに入っていない**（リポジトリの `Json/Metro.json` はメトロ-1 のまま）。CLAUDE.md の 0 章には行が足してある（コミットされていない） | エディタを閉じて `Claude_deliver\metro-3\Json\Metro.json` で `Json\Metro.json` を上書き（メトロ-2 の分も入っている）→ CLAUDE.md と一緒にコミット |
| **HB-1**（キャラの当たり判定を体に合わせる。当たり判定のセッション） | 計画（`Claude_deliver\HB-plan\当たり判定_計画.md`）と HB-1 のファイル（`Claude_deliver\HB-1`）を作ったが、**貼っていない**。計画の質問 Q1〜Q6 にまだ答えていない。CLAUDE.md にはまだ書かれていない | 当たり判定のセッションで続ける（4 章） |

**ノートPCを離れる前にしておくとよいこと**：NAV-0 の2点を直してビルド → `Metro.json` を上書き → まとめてコミットして push。できなければ、NAV-0 の変更は捨てて（`git checkout -- .` と `NavigationData.h` を消す）デスクトップの AI のセッションで貼り直してもよい（中身は 2 章の表と `Claude_deliver\NAV-0`）。

### リポジトリの外にあって、デスクトップへ持っていく物

| 物 | 場所（ノートPC） | 要るわけ |
|---|---|---|
| **`Claude_deliver` フォルダ全体** | `C:\Users\2240192\Desktop\Claude_deliver\` | 計画書（`NavMesh-plan`・`HB-plan`・`SMB-plan`）、まだ貼っていない物（`metro-3`・`HB-1`・`NAV-0`）、渡したコードの控え。CLAUDE.md の中のパスもここを指している |
| 基準の資料2つ | `Claude用_協力型PvE_FPS_プロジェクト共有資料.docx`（ゲームの仕様）・`AI_Editor_Project_Specification_for_Claude.docx`（AI Editor）。CLAUDE.md には `C:\Users\2240192\Desktop\` にあると書いてあるが、2026-12-19 に見たら Desktop の直下には無かった。どこにあるか確かめて持っていく | 0 章・12 章の元の資料 |
| Claude のメモリ | `C:\Users\2240192\.claude\projects\C--Users-2240192-Desktop-Work\memory\` | **デスクトップには引き継がれない**。中身は 7 章に写したので、ファイルを持っていかなくてもよい |
| 作業用の複製 | `C:\Users\2240192\ClaudeScratch\` | 要らない（デスクトップで作り直す） |

- デスクトップのユーザー名が `2240192` でないときは、CLAUDE.md の中の `C:\Users\2240192\...` のパス（`Claude_deliver`・`ClaudeScratch`・MSBuild の手順など）を読み替える。メインのセッションに「このPCのパスに合わせて CLAUDE.md を直して」と頼むとよい。
- デスクトップに要る物：Visual Studio 2022（C++ のデスクトップ開発、v143）、Git、Claude（デスクトップアプリの Code タブ）。

---

## 3. ここまでにやったこと（くわしくは CLAUDE.md の 0 章・12 章）

### ゲームのロードマップ（0 章）
| 段階 | 状況 |
|---|---|
| 1 3人チーム（ロール選択・プレイヤー＋AI 仲間2人） | 済み |
| 2 基本の AI 戦闘（ついて来る・撃つ・Support の回復） | 済み |
| 3 武器（連射・装弾数・リロード） | 仕組みだけ済み。ロールごとの武器の値は、まだ3ロールとも同じ仮の値 |
| 4 ダウン・蘇生 | 済み |
| 5 ウェーブ・勝敗（案内ロボット・止まる場所のウェーブ・仮のボス・島の Stage・Result の画面） | 済み（Title → ロール選択 → Stage → Result が一周する） |
| 6 アビリティ | まだ（AI Editor の後に始める、と決めた） |
| 7 ボス・敵 / 8 UI・演出・調整 / 9 AI の高度化 | まだ |

### 見た目（0 章「見た目：ロールのモデルと武器」）
- 見た目-1〜3 済み：ロールごとの兵士のモデル（ATK＝DPS・SUP＝Support・TANK＝Tank）、手に持つ武器（`WeaponModelComponent`。骨に付ける）、ロールごとの着せ替え Prefab（`Look_○○`）、一人称の武器の反動・揺れ・持ち替え、銃口から出る線。

### Stage
- 島（`Json/Stage.json`、`MP_Island2.glb`）は完成している。
- **地下鉄のトンネル（`Json/Metro.json`、`Metro_light.glb`）に作り替え中**：メトロ-1（Scene と見た目）は済み、メトロ-2（経路探索の範囲）・メトロ-3（道・止まる場所・Spawner・ボス）はファイルを渡したところ（2 章）。

### AI Editor（12 章。AI のセッション）
- AI 仲間の判断を **Behavior Tree** に移した（AI-1〜AI-5）。木は `Data/AI/Ally.bt.json`。
- BT の保存と、**エディタ**（「Behavior Tree」ウィンドウ。見る・直す・保存・元に戻す・ロールごとの木）（AI-6〜AI-7c）。
- **AI Perception**（見る・聞く・攻撃された。知った敵だけ撃つ）（AI-8a〜8d）。
- **Utility AI**（手の行動＝回復・起こす・撃つ・リロードを点数で選ぶ。点数の表示）（AI-9a〜9c）。
- AI 仲間どうしが重ならない（AI-9d）。
- F3 で AI の頭の中（Blackboard・BT・Perception・点数）を画面に出せる。

### そのほか
- 当たり判定の BVH（大きいメッシュでも速い）、草・海を当たり判定から外す、NavGrid を地面から作る、Inspector の折りたたみ、など（0 章の 5-4）。
- Shader：Toon・PBR（GGX・IBL の映り込み）・空のキューブマップ・ポストプロセス（輪郭線・彩度）。一区切り済み（9 章・11 章）。
- Animation：Animator・ステートマシン・Blend Space・LayeredBlend・エイムオフセット・モンタージュ・通知・グラフのエディタ。一区切り済み（6 章）。

---

## 4. これからやること（分野ごと）

| 分野（セッション） | 次にやること | 資料 |
|---|---|---|
| **ゲーム** | ① `Metro.json` を入れてコミット（2 章）② **メトロ-4**：Metro を通しで遊んで長さ・難しさを見る。メトロ-3 の自動の試しで「AI 仲間がボスを撃たなかった」ので、STOP 4 でプレイヤーが横へ動いて仲間が撃ち始めるか確かめる（撃たなければ原因を調べる）③ エフェクト（FX-1〜4。撃ったときのマズルフラッシュ・着弾など。エフェクトのセッションを作るか決める）④ 段階 6 アビリティ（計画から） | CLAUDE.md 0 章「Metro の Stage」 |
| **AI** | ① NAV-0 を直してコミット（2 章）② **NAV-1〜4**：Recast & Detour で NavMesh（ユーザーが選んだ）。NAV-1 の前に、GitHub の `recastnavigation/recastnavigation` v1.6.0（zlib）を取ってきて `External/recastnavigation/` に `Recast/` と `Detour/` を置く（取ってくるのはユーザー）。`Game/NavBake` を共用にするので、始める前にゲームのセッションと順番を決める ③ AI-10 EQS ④ AI-11 AI Debugger | `Claude_deliver\NavMesh-plan\NavMesh_計画.md`、CLAUDE.md 12 章 |
| **当たり判定（物理）** | 計画の Q1〜Q6 に答えて、HB-1（骨に付いて動くカプセルを自動で作る・画面に出す。動きは変えない）を貼る → HB-2〜5。版 34 を使う見込み。**CLAUDE.md にまだこのセッションの章・担当の行が無い**ので足す | `Claude_deliver\HB-plan\当たり判定_計画.md`、`Claude_deliver\HB-1` |
| **Animation** | StateMachineBehaviour（ステートに入った・出た、で呼ばれる部品）の計画がある。始めるかはユーザーが決める。Anim Graph のキャンバスを `Editor/NodeCanvas` に移すかの検討（急がない） | `Claude_deliver\SMB-plan\StateMachineBehaviour_計画.md`、CLAUDE.md 11 章の表 |
| **Shader / PostProcess** | 決まった作業は無い。候補：部位ごとの材質、`diffuse_iem` で環境光、シェーダのホットリロードを動かす（9 章・11 章）。エフェクトの描画（加算合成・ビルボード）を手伝う | CLAUDE.md 9 章 |
| **エフェクト・サウンド・UI・軽量化**（まだ無いセッション） | 作るかはユーザーが決める。おすすめの順は エフェクト → サウンド → UI → 軽量化 | CLAUDE.md 2 章「増やすとよいセッションの案」 |

### 保存の版（Scene の `kSchemaLatest`）
- 今は **33**。**次は 34**。当たり判定のセッション（HB-4）が 34 を使う見込み、AI の NAV-4 はその次。**上げる前にメインのセッションで番号を割り当てる**（2つのセッションが同じ番号を使うと古いファイルが読めなくなる）。

### まだ決めていないこと（勝手に決めない。案を出してユーザーが選ぶ）
- ゲーム：ロールごとの武器の種類と値、アビリティの中身、ULT、敵の種類と数（今は 5 / 6 / 8・ボス 1）、ボスの攻撃、エフェクトのセッションを作るか
- AI：作った NavMesh のファイルを Git に入れるか・キャラの設定を NavBounds に持つか（おすすめのまま仮に進めている）
- 当たり判定：計画の Q1〜Q6
- Animation：StateMachineBehaviour を始めるか

---

## 5. セッションの分け方（メイン → fork）

### メインのセッションの役割
- **コードは書かない。** 全体の順番を決める・CLAUDE.md を直す・11 章「セッション間の引き継ぎ」の表を見る・保存の版の番号を割り当てる・分野のセッションを fork して最初の指示を書く。
- ユーザーが「次は何をする？」と聞いたら、4 章の表と CLAUDE.md の 11 章から答える。
- 分野のセッションが同じファイル（共通のファイル：`InspectorPanel.cpp`・`StageSerializer.cpp`・`ViewportPanel.cpp`・`Engine.cpp`・`EngineConfig.h`・`CLAUDE.md`）を同時に触らないよう、順番を決める。

### 分野のセッション（CLAUDE.md 2 章の担当の表。PostProcess と当たり判定は表に足す）
| セッション | 主に触る所 |
|---|---|
| ゲーム | `Components/`、`Game/`、ゲームの Prefab・Scene、HUD（`Editor/` の `*Overlay`） |
| AI | `AI/`、AI 仲間の判断（`AllyComponent.*`・BT の Task / Service）、AI のエディタ（`Editor/` の BT・Perception の画面） |
| Shader | `Shader/`、`Graphics/`（PostProcess を分けるなら、`Graphics/PostProcess*` と `Shader/PostProcess*` はそちらへ） |
| PostProcess（新しく分けるなら） | `Graphics/PostProcess.*`・`PostProcessSettings`、`Shader/PostProcessPS.hlsl`・`PostProcess.hlsli`、Environment パネルのポストプロセスの欄 |
| Animation | `Animation/`、`Systems/AnimationSystem`、Anim Graph のエディタ、`AnimGraphSerializer` |
| 当たり判定（物理） | `Physics/`、`HitboxComponent`、`Editor/HitboxOverlay`（HB-1） |
| エフェクト・サウンド・UI・軽量化 | 作ったときに決める（CLAUDE.md 2 章の案） |

### fork したセッションに最初に送る文（例）
```
あなたは〇〇のセッションです。CLAUDE.md の 2 章（担当の表・分野をまたぐ作業の引き継ぎ）と〇章、11 章「セッション間の引き継ぎ」、HANDOFF.md の 4 章の〇〇の行を読み直してください。
次にやること：（4 章の表から）
始める前に git status と git log を見て、ほかのセッションの変更がコミットされているか確かめてください。
```

### 分野をまたぐ作業（CLAUDE.md 2 章）
- 各セッションは自分の担当だけを作り、ほかの分野に入る所で止めて「ここから先は〇〇のセッションで」とユーザーに伝える。伝えるのは自分の分がコミットされた後。
- つなぐ所（関数・出来事の名前）は先に作る側が用意する（UE の Gameplay Cue・Anim Notify と同じ考え方）。
- 引き継ぎは CLAUDE.md の 11 章の表にも書く。

---

## 6. デスクトップで最初にすること

1. （ノートPCで）2 章の「離れる前にしておくとよいこと」を済ませて push。
2. `Claude_deliver` と基準の資料2つをデスクトップへ持っていく（USB・クラウドなど）。置き場所は `C:\Users\<名前>\Desktop\` にすると CLAUDE.md のパスと合う。
3. デスクトップでリポジトリを clone（または pull）し、VS 2022 で `Game.sln` を開いて Debug と Release でビルドできるか確かめる。
4. Claude のデスクトップアプリでリポジトリのフォルダを開き、メインのセッションを作って 1 章の文を送る。
5. メインのセッションから、分野のセッションを fork する（5 章）。

---

## 7. 作業のルール（ノートPCの Claude のメモリにあった物。デスクトップでもメモリに入れる）

1. **ソースコードを直接編集しない。push・commit もしない。** 変更は貼り付け用のコードで渡し、ユーザーが貼ってコミットする（CLAUDE.md 1 章）。
2. **読みながらコピペできる形で渡す**（就職作品なので、ユーザーがコードを理解して貼る）。新しいファイルは全文。既存のファイルは「どこに貼るか（**行番号ではなく実際の行のコード**）＋前後の行＋説明」。変更が多い所は関数・ブロックごとの `.txt`（中身はコードだけ）を `Claude_deliver/<ステップ>/paste/` に置き、場所と説明はチャットに書く。1〜2 行の変更はチャットに直接。丸ごとの差し替えファイル一式は避ける。既存ファイルのコードはチャットの返事にも必ず出す（.md だけにしない）。
3. **貼る場所ははっきり書く。** 波かっこの内側か外側か、消してはいけない行まで書く。
4. **渡すファイルは UTF-8（BOM 付き）・CRLF**（`.hlsl` / `.hlsli` だけは BOM なし）。置き場所は `Desktop\Claude_deliver\<ステップ名>\`、ファイルとしても送る。VS で新しく作ったファイルは BOM なし・Shift-JIS で保存されることがあるので、「UTF-8 シグネチャ付きで保存」まで手順に書く（2026-12-19 の NAV-0 でも BOM なしで壊れた）。
5. **作業用の複製で確かめる。** スクリプトは絶対パスで書き、相対パスと `cd` に頼らない。`.bat` に日本語を書かない。終わったら `git status` でリポジトリが変わっていないことを確かめる。作業用の複製は Temp の下だと消えることがあるので、`C:\Users\<名前>\ClaudeScratch\` に置く。
6. **ゲームを何度も続けて起動しない。** 1〜2 回ならよい。細かい動きはユーザーが Play して確かめるので、渡すときは「想定している動き」を具体的に書く。
7. ゲームの方向は協力型 PvE（プレイヤー＋AI 仲間2人、Tank / DPS / Support）。基準の資料はデスクトップの docx（0 章）。
8. AI Editor（BT・Utility・Perception・EQS・Debugger）は AI のセッションが進める。UI は日本語。段階 6 より先に始めると決めた（12 章）。
