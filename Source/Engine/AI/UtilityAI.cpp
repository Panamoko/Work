#include "Engine/AI/UtilityAI.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/Game/GameContext.h"
#include "Engine/Scene/World.h"
#include "Engine/Components/TransformComponent.h"
#include "Engine/Components/HPComponent.h"
#include <algorithm>
#include <cmath>

namespace uel {

    // ---- カーブ・正規化・補正 ----
    float UtilityCurve::Evaluate(float x) const
    {
        float y = 0.0f;
        switch (type) {
        case UtilityCurveType::Linear:
            y = slope * (x - shiftX) + shiftY;
            break;
        case UtilityCurveType::Power:
            // 0 より小さい数のべき乗は形が崩れる（0.5 乗なら計算できない）ので、根元を 0 で止める
            y = slope * std::pow((std::max)(x - shiftX, 0.0f), exponent) + shiftY;
            break;
        case UtilityCurveType::Logistic:
            y = 1.0f / (1.0f + std::exp(-slope * (x - shiftX))) + shiftY;
            break;
        case UtilityCurveType::Step:
            y = ((x >= shiftX) ? slope : 0.0f) + shiftY;
            break;
        }
        if (!(y >= 0.0f)) return 0.0f;      // マイナスと NaN（計算できなかった値）は 0
        return (std::min)(y, 1.0f);
    }

    float UtilityNormalize(float raw, float rangeMin, float rangeMax)
    {
        if (rangeMax == rangeMin) return (raw >= rangeMax) ? 1.0f : 0.0f;
        const float t = (raw - rangeMin) / (rangeMax - rangeMin);
        return (std::min)((std::max)(t, 0.0f), 1.0f);
    }

    // Infinite Axis Utility System の補正：足りない分（1 − score）の一部を、点数に比例して足し戻す。
    // n = 1 なら modFactor = 0 で score のまま。n が増えるほど多く足し戻す
    float UtilityCompensate(float score, int considerationCount)
    {
        if (considerationCount <= 1) return score;
        const float modFactor = 1.0f - 1.0f / static_cast<float>(considerationCount);
        const float makeUp = (1.0f - score) * modFactor;
        return score + makeUp * score;
    }

    // ---- UtilityScore ----
    namespace {
        // HP の割合（0〜1）。HPComponent が無い・最大が 0 なら取れない
        bool HealthRatio(Entity& e, float& out)
        {
            const auto* hp = e.GetComponent<HPComponent>();
            if (!hp || hp->maxHp <= 0.0f) return false;
            out = (std::min)((std::max)(hp->hp / hp->maxHp, 0.0f), 1.0f);
            return true;
        }
    }

    bool BTDecorator_UtilityScore::RawInput(const BTContext& ctx, float& out) const
    {
        switch (input) {
        case UtilityInput::Constant:   out = value; return true;
        case UtilityInput::SelfHealth: return HealthRatio(ctx.game.self, out);
        default: break;
        }

        // ここから下はキーを使う入力
        const Blackboard& bb = ctx.blackboard;
        if (!key.IsValid() || key.index >= bb.KeyCount()) return false;
        const BlackboardKeyType type = bb.KeyType(key.index);
        if (input == UtilityInput::KeyValue) {
            switch (type) {
            case BlackboardKeyType::Bool:  out = bb.GetBool(key) ? 1.0f : 0.0f; return true;
            case BlackboardKeyType::Int:   out = static_cast<float>(bb.GetInt(key)); return true;
            case BlackboardKeyType::Float: out = bb.GetFloat(key); return true;
            case BlackboardKeyType::Entity: {
                const EntityId id = bb.GetEntity(key);
                out = (id.IsValid() && ctx.game.world.Get(id) != nullptr) ? 1.0f : 0.0f;       // 消えた相手は「いない」
                return true;
            }
            default: return false;      // Vector は1つの数にならない
            }
        }

        // DistanceToKey・HealthOfKey：キーの Entity がまだ World にいるときだけ
        if (type != BlackboardKeyType::Entity) return false;
        const EntityId id = bb.GetEntity(key);
        Entity* other = id.IsValid() ? ctx.game.world.Get(id) : nullptr;
        if (!other) return false;
        if (input == UtilityInput::HealthOfKey) return HealthRatio(*other, out);

        const auto* a = ctx.game.self.GetComponent<TransformComponent>();
        const auto* b = other->GetComponent<TransformComponent>();
        if (!a || !b) return false;
        const float dx = b->position.x - a->position.x;
        const float dy = b->position.y - a->position.y;
        const float dz = b->position.z - a->position.z;
        out = std::sqrt(dx * dx + dy * dy + dz * dz);
        return true;
    }

    float BTDecorator_UtilityScore::Score(const BTContext& ctx) const
    {
        float raw = 0.0f;
        if (!RawInput(ctx, raw)) return 0.0f;           // 取れない材料は 0 点（掛け算なので、その行動はしない）
        return curve.Evaluate(UtilityNormalize(raw, rangeMin, rangeMax));
    }

    namespace {
        // ファイルに書く名前（列挙の順）
        const char* const kInputNames[] = { "Constant", "KeyValue", "DistanceToKey", "HealthOfKey", "SelfHealth" };
        const char* const kCurveNames[] = { "Linear", "Power", "Logistic", "Step" };
    }

    void BTDecorator_UtilityScore::VisitProperties(BTPropertyVisitor& v)
    {
        // input を先に見せる（読み込みでは、ここで入力が決まってから、要る項目だけを読む）
        VisitEnum(v, "input", input, kInputNames);
        if (input == UtilityInput::Constant) v.Float("value", value);
        if (UsesKey()) {
            const unsigned types = (input == UtilityInput::KeyValue)
                ? (BTKeyType(BlackboardKeyType::Bool) | BTKeyType(BlackboardKeyType::Int) | BTKeyType(BlackboardKeyType::Float) | BTKeyType(BlackboardKeyType::Entity))
                : BTKeyType(BlackboardKeyType::Entity);
            v.Key("key", key, types);
        }
        v.Float("rangeMin", rangeMin);
        v.Float("rangeMax", rangeMax);
        VisitEnum(v, "curve", curve.type, kCurveNames);
        v.Float("slope", curve.slope);
        v.Float("exponent", curve.exponent);
        v.Float("shiftX", curve.shiftX);
        v.Float("shiftY", curve.shiftY);
    }

    // ---- UtilitySelector ----
    float BTComposite_UtilitySelector::ScoreChild(const BTContext& ctx, const BTNode& child)
    {
        // 材料の数を先に数える（補正に使う）。UtilityScore かどうかは dynamic_cast で見分ける（子は数個・材料も数個なので軽い）
        int n = 0;
        for (int i = 0; i < child.DecoratorCount(); ++i)
            if (dynamic_cast<const BTDecorator_UtilityScore*>(&child.DecoratorAt(i))) ++n;
        if (n == 0) return 0.0f;

        float total = 1.0f;
        for (int i = 0; i < child.DecoratorCount(); ++i) {
            const auto* u = dynamic_cast<const BTDecorator_UtilityScore*>(&child.DecoratorAt(i));
            if (!u) continue;
            total *= UtilityCompensate(u->Score(ctx), n);
            if (total <= 0.0f) return 0.0f;             // 1つでも 0 なら 0（残りは調べない）
        }
        return total;
    }

    bool BTComposite_UtilitySelector::Validate(std::string& error) const
    {
        if (ChildCount() <= kMaxChildren) return true;
        error = "UtilitySelector can have at most " + std::to_string(kMaxChildren) + " children. now " + std::to_string(ChildCount());
        return false;
    }

    BTStatus BTComposite_UtilitySelector::OnTick(BTContext& ctx, std::uint8_t* mem) const
    {
        Memory& m = Mem<Memory>(mem);
        const int n = ChildCount();
        float score[kMaxChildren];
        for (int i = 0; i < n; ++i) score[i] = ScoreChild(ctx, ChildAt(i));

        int skip = -1;      // このフレームはもう試さない子（動いていて Failure で終わった子）
        if (m.child >= 0) {
            const int cur = m.child;
            m.child = -1;
            // 今の子より switchMargin より高い点数で、入れる子があるか（ヒステリシス）
            bool switchChild = false;
            for (int i = 0; i < n; ++i) {
                if (i != cur && score[i] > score[cur] + switchMargin && ctx.CanEnter(ChildAt(i))) { switchChild = true; break; }
            }
            if (!switchChild) {
                const BTStatus r = ctx.Run(ChildAt(cur));
                if (r == BTStatus::Running) { m.child = cur; return r; }
                if (r == BTStatus::Success) return r;
                skip = cur;                 // Failure：ほかの子を点数の順に試す（Selector で次の子へ進むのと同じ）
            }
            else {
                ctx.Abort(ChildAt(cur));    // 乗り換える：今の子を止めて、下で点数の順に選び直す
            }
        }

        // 点数の高い順に並べる（挿入ソート。同点は左の子が先。子は数個なので速く、メモリも確保しない）。点数 0 の子は外す
        int order[kMaxChildren];
        int count = 0;
        for (int i = 0; i < n; ++i) {
            if (i == skip || score[i] <= 0.0f) continue;
            int j = count++;
            while (j > 0 && score[order[j - 1]] < score[i]) { order[j] = order[j - 1]; --j; }
            order[j] = i;
        }
        // Selector と同じく、最初に Success か Running になった子を使う（Decorator が通らない子は Run が Failure を返す）
        for (int k = 0; k < count; ++k) {
            const int i = order[k];
            const BTStatus r = ctx.Run(ChildAt(i));
            if (r == BTStatus::Running) { m.child = i; return r; }
            if (r == BTStatus::Success) return r;
        }
        return BTStatus::Failure;
    }

    void RegisterUtilityBTNodes(BTNodeRegistry& registry)
    {
        registry.RegisterNode<BTComposite_UtilitySelector>(u8"UtilitySelector：点数の高い子から試す（点数は子の UtilityScore）");
        registry.RegisterDecorator<BTDecorator_UtilityScore>(u8"UtilityScore：子の点数の材料（入力 → 0〜1 → カーブ）");
    }

} // namespace uel
