#pragma once
#include "Engine/AI/BehaviorTree.h"

namespace uel {

    // Utility AI（AI-9a）。いくつかの行動に 0〜1 の点数を付け、いちばん高い行動を選ぶ仕組み。
    // BT のノードとして入れる（CLAUDE.md 12章でユーザーが選んだ。UE のコミュニティの BTUtility プラグインと同じ形）：
    //   ・UtilitySelector（Composite）：子の点数を毎回比べ、高い子から試す（Selector の「前の子から」の代わりに「点数の高い子から」）
    //   ・UtilityScore（Decorator）：子に付けて、その子の点数の材料（Consideration）を1つ作る。入力1つ → 0〜1 に直す → カーブ
    // 点数のまとめ方は「掛け算＋補正」（Dave Mark の Infinite Axis Utility System）。
    //   ・材料の点数を掛け合わせるので、どれか1つが 0 ならその行動はしない（「弾が 0 なら撃たない」が書ける）
    //   ・材料が多いほど掛け算で点数が下がるので、材料の数 n に合わせて少し持ち上げる（補正）

    // ---- 点数のカーブ（UE の Curve Float に当たる。式で持つので、ファイルには数字が数個だけ）----
    // x は 0〜1 に直した入力。結果は 0〜1 に切りそろえる。初めの値（傾き 1・べき 1・ずらし 0）は y = x
    enum class UtilityCurveType : std::uint8_t {
        Linear,     // y = slope × (x − shiftX) + shiftY
        Power,      // y = slope × (x − shiftX)^exponent + shiftY（exponent 2 で「少ないうちは低く、多くなると急に上がる」）
        Logistic,   // y = 1 / (1 + e^(−slope × (x − shiftX))) + shiftY（S 字。shiftX が真ん中、slope が急さ。10 くらいで使う）
        Step,       // y = (x ≥ shiftX なら slope、それ以外 0) + shiftY（しきい値で切り替える）
    };                                                  // 並び順を変えない（ファイルには名前で書くが、増やすときは末尾）

    struct UtilityCurve {
        UtilityCurveType type = UtilityCurveType::Linear;
        float slope = 1.0f;
        float exponent = 1.0f;
        float shiftX = 0.0f;
        float shiftY = 0.0f;

        float Evaluate(float x) const;
    };

    // 入力を rangeMin〜rangeMax から 0〜1 に直す（範囲の外は端に切りそろえる。min > max なら向きが逆になる）
    float UtilityNormalize(float raw, float rangeMin, float rangeMax);

    // 材料の数 n に合わせた補正（Infinite Axis Utility System の Compensation Factor）。
    // 1つの材料の点数 score を、n 個で掛け合わせても下がりすぎないように持ち上げる。n が 1 なら score のまま
    float UtilityCompensate(float score, int considerationCount);

    // ---- 入力（何を見て点数を付けるか）。ファイルには名前で書く。増やすときは末尾 ----
    enum class UtilityInput : std::uint8_t {
        Constant,       // 決まった値（value）。「この行動のもともとの重み」に使う
        KeyValue,       // Blackboard のキーの値。Float・Int はそのまま、Bool は 0 / 1、Entity は「相手がいるか」で 0 / 1
        DistanceToKey,  // 自分から、キーの Entity までの距離（m。相手がいなければ点数 0）
        HealthOfKey,    // キーの Entity の HP の割合（0〜1。HPComponent が無い・相手がいなければ点数 0）
        SelfHealth,     // 自分の HP の割合（0〜1）
    };

    // ---- UtilityScore（Decorator）：点数の材料を1つ ----
    // 条件としてはいつも通す（入ってよいかは決めない。点数を出すだけ）。だから「反対にする」は使わない。
    // 点数は UtilitySelector が子を比べるときに読む（ほかの Composite の下に置いても何もしない）
    class BTDecorator_UtilityScore : public BTDecorator {
    public:
        explicit BTDecorator_UtilityScore(std::string name = {}, UtilityInput input = UtilityInput::Constant, float value = 1.0f)
            : BTDecorator(std::move(name)), input(input), value(value) {
        }
        const char* TypeName() const override { return "UtilityScore"; }
        void VisitProperties(BTPropertyVisitor& v) override;

        // この材料の点数（0〜1）。入力が取れなければ 0
        float Score(const BTContext& ctx) const;
        // 入力そのもの（0〜1 に直す前。表示用。取れなければ false）
        bool RawInput(const BTContext& ctx, float& out) const;
        // 0〜1 に直した入力（カーブに入れる x）。取れなければ −1（AI-9b。Score はこれをカーブに入れる）
        float Input01(const BTContext& ctx) const;

        // ---- 表示用（AI-9b。BT エディタのカーブの絵など）----
        const UtilityCurve& Curve() const { return curve; }
        UtilityInput InputType() const { return input; }
        float RangeMin() const { return rangeMin; }
        float RangeMax() const { return rangeMax; }
        // 入力が Constant のときだけ、ゲーム無しで点数を出す（ファイルの木を見ているとき）
        bool ConstantScore(float& out) const;

    protected:
        bool CalculateRawCondition(const BTContext& ctx) const override { (void)ctx; return true; }

    private:
        bool UsesKey() const { return input == UtilityInput::KeyValue || input == UtilityInput::DistanceToKey || input == UtilityInput::HealthOfKey; }

        UtilityInput  input;
        float         value;                // Constant のときの値
        BlackboardKey key;                  // キーを使う入力のときだけ（それ以外はファイルにも書かない）
        float         rangeMin = 0.0f;      // 入力をこの範囲で 0〜1 に直す（距離なら 0〜25 m など）
        float         rangeMax = 1.0f;
        UtilityCurve  curve;
    };

    // ---- UtilitySelector（Composite）：点数の高い子から試す ----
    // 毎回（入るたび・動いている間は毎フレーム）子の点数を出し、高い順に Selector と同じく試す：
    //   最初に Success か Running になった子を使う。Failure なら次に点数の高い子へ。点数 0 の子は試さない。
    //   同点は左の子が先（Selector と同じ並び）。UtilityScore の付いていない子は点数 0。
    // 今の子を少しひいきする（switchMargin。点数が少し揺れるたびに行動が替わるのを防ぐ。ヒステリシス）：
    //   ・子が動いている（Running）間は、ほかの子の点数が今の子より switchMargin 以上高くなったときだけ乗り換える。
    //   ・1フレームで終わる子（AI 仲間の手の Task）にも効くように、1つ前のフレームに使った子は、
    //     点数に switchMargin を足してから順番を決める（IAUS の momentum。AI-9c）。
    //     足すのは順番を決めるときだけで、表示の点数（Scores）は足す前のまま。
    // Decorator の LowerPriority の止め方は使わない（優先度は点数で決まるので）。
    class BTComposite_UtilitySelector : public BTComposite {
    public:
        static constexpr int kMaxChildren = 16;      // 点数を置く配列の大きさ（毎フレームのメモリ確保をしない）
        static constexpr int kMaxFactors = 4;        // 表示用に入力を残す、1つの子の UtilityScore の数（5つ目から後ろは残さない。AI-9b）

        explicit BTComposite_UtilitySelector(std::string name = {}, float switchMargin = 0.1f)
            : BTComposite(std::move(name)), switchMargin(switchMargin) {
        }
        const char* TypeName() const override { return "UtilitySelector"; }
        void VisitProperties(BTPropertyVisitor& v) override { v.Float("switchMargin", switchMargin); }
        float SwitchMargin() const { return switchMargin; }

        // 子の点数（UtilityScore を全部掛け合わせ、補正したもの）。
        // inputs を渡すと、UtilityScore ごとの 0〜1 にした入力を kMaxFactors 個まで入れる（取れなかった・調べなかった材料は −1。AI-9b）
        static float ScoreChild(const BTContext& ctx, const BTNode& child, float* inputs = nullptr);
        // 材料が全部 Constant の子だけ、ゲーム無しで点数を出す（ファイルの木を見ているときの表示用。AI-9b）
        static bool ConstantScore(const BTNode& child, float& out);

        // ---- 表示用：最後に点数を出したときの値（AI-9b）----
        // AI ごとの memory に残す（UE の BT デバッガが Node Memory を読むのと同じ）。選び方には使わない
        struct Scores {
            std::uint32_t tick;                         // 出したときの BTInstance::TickCount（0 = まだ出していない）
            int   picked;                               // そのときに使った子（Success か Running を返した子。−1 = 無し）
            float score[kMaxChildren];                  // 子の点数
            float input[kMaxChildren][kMaxFactors];     // 子の UtilityScore ごとの、0〜1 にした入力（−1 = 取れなかった・調べていない）
        };
        // この AI の最後の点数。まだ出していなければ nullptr
        const Scores* LastScores(const BTInstance& inst) const;

    protected:
        struct Memory {
            int    child;       // 動いている子の番号（-1 = 無し）
            Scores scores;      // 表示用（AI-9b）
        };
        std::uint32_t MemorySize() const override { return sizeof(Memory); }
        void InitMemory(std::uint8_t* mem) const override;
        BTStatus OnTick(BTContext& ctx, std::uint8_t* mem) const override;
        bool Validate(std::string& error) const override;

    private:
        float switchMargin;
    };

    // ---- 表示用の入口（AI-9b。BT エディタと F3 の表が使う）----
    struct UtilityChildView {
        float score = 0.0f;     // 点数（0〜1）
        bool  live = false;     // true = AI が出した点数 / false = 材料が全部 Constant なので、ゲーム無しで計算した点数
        bool  fresh = false;    // live のとき、このフレームに出した点数か（木が止まっている間は古いまま）
        bool  picked = false;   // live のとき、そのときに使った子か
    };
    // nodeIndex のノードが UtilitySelector の子なら、その点数を out に入れて true。
    //   inst があれば（その木を動かしている AI）、AI が最後に出した点数。無ければ、材料が全部 Constant のときだけ
    bool UtilityChildScore(const BehaviorTree& tree, const BTInstance* inst, int nodeIndex, UtilityChildView& out);
    // nodeIndex のノードの decoratorIndex 番目（UtilityScore）が、AI が最後に使った 0〜1 の入力。取れなければ false
    bool UtilityFactorInput(const BehaviorTree& tree, const BTInstance& inst, int nodeIndex, int decoratorIndex, float& out);


    // Utility のノードを、種類の名前から作れる表に登録する（RegisterBuiltinBTNodes が呼ぶ）
    class BTNodeRegistry;
    void RegisterUtilityBTNodes(BTNodeRegistry& registry);

} // namespace uel
