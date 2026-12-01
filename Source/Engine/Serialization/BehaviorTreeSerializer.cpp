#include "Engine/Serialization/BehaviorTreeSerializer.h"
#include "Engine/AI/BehaviorTree.h"
#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/Config/EngineConfig.h"

#include <cereal/external/rapidjson/document.h>
#include <cereal/external/rapidjson/prettywriter.h>
#include <cereal/external/rapidjson/stringbuffer.h>
#include <cereal/external/rapidjson/error/en.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

namespace uel {
    namespace {
        namespace rj = CEREAL_RAPIDJSON_NAMESPACE;

        // ファイルの形の版。形そのもの（項目の置き方）を変えたら +1 して、読む側で「その版にある物だけ読む」ようにする
        //   1 … 最初の形（AI-6）
        //   2 … ノードのエディタ上の箱の位置 "x" / "y"（AI-7b。無いノードはエディタが開いたときに自動で並べる）
        constexpr int kBehaviorTreeFileVersion = 2;

        using Writer = rj::PrettyWriter<rj::StringBuffer>;

        const char* const kAbortNames[] = { "None", "Self", "LowerPriority", "Both" };              // BTAbortMode の順
        const char* const kKeyTypeNames[] = { "Bool", "Int", "Float", "Vector", "Entity" };         // BlackboardKeyType の順

        // float を、読み直すと同じ値に戻るいちばん短い 10 進数で書く（0.3f が 0.30000001192092896 にならないように）
        void WriteFloat(Writer& w, float f)
        {
            char buf[32];
            for (int p = 1; p <= 9; ++p) {
                std::snprintf(buf, sizeof(buf), "%.*g", p, f);
                if (std::strtof(buf, nullptr) == f) break;
            }
            w.Double(std::strtod(buf, nullptr));
        }

        // ---- 保存：設定値を JSON のオブジェクトに書く ----
        class WriteVisitor : public BTPropertyVisitor {
        public:
            WriteVisitor(Writer& w, const Blackboard& bb) : w(w), bb(bb) {}
            void Float(const char* name, float& value) override { w.Key(name); WriteFloat(w, value); }
            void Int(const char* name, int& value) override { w.Key(name); w.Int(value); }
            void Bool(const char* name, bool& value) override { w.Key(name); w.Bool(value); }
            void Enum(const char* name, int& value, const char* const* names, int count) override
            {
                w.Key(name);
                if (value >= 0 && value < count) w.String(names[value]);
                else w.Int(value);      // 知らない値（ふつうは無い）。読むときにエラーになる
            }
            void Key(const char* name, BlackboardKey& key, unsigned allowedTypes) override
            {
                (void)allowedTypes;
                w.Key(name);
                w.String((key.IsValid() && key.index < bb.KeyCount()) ? bb.KeyName(key.index).c_str() : "");
            }
        private:
            Writer& w;
            const Blackboard& bb;
        };

        // 設定値の一覧を "props": { ... } として書く。保存は値を読むだけなので const を外して Visitor に渡す
        template <class T> void WriteProps(Writer& w, const T& element, const Blackboard& bb)
        {
            w.Key("props");
            w.StartObject();
            WriteVisitor v(w, bb);
            const_cast<T&>(element).VisitProperties(v);
            w.EndObject();
        }

        void WriteNode(Writer& w, const BTNode& n, const Blackboard& bb)
        {
            w.StartObject();
            w.Key("type"); w.String(n.TypeName());
            w.Key("name"); w.String(n.Name().c_str());
            if (n.HasEditorPos()) {             // エディタ上の箱の位置（版 2）
                w.Key("x"); WriteFloat(w, n.EditorX());
                w.Key("y"); WriteFloat(w, n.EditorY());
            }
            WriteProps(w, n, bb);
            if (n.DecoratorCount() > 0) {
                w.Key("decorators");
                w.StartArray();
                for (int i = 0; i < n.DecoratorCount(); ++i) {
                    const BTDecorator& d = n.DecoratorAt(i);
                    w.StartObject();
                    w.Key("type"); w.String(d.TypeName());
                    w.Key("name"); w.String(d.Name().c_str());
                    w.Key("abort"); w.String(kAbortNames[static_cast<int>(d.AbortMode())]);
                    w.Key("inverse"); w.Bool(d.IsInversed());
                    WriteProps(w, d, bb);
                    w.EndObject();
                }
                w.EndArray();
            }
            if (n.ServiceCount() > 0) {
                w.Key("services");
                w.StartArray();
                for (int i = 0; i < n.ServiceCount(); ++i) {
                    const BTService& s = n.ServiceAt(i);
                    w.StartObject();
                    w.Key("type"); w.String(s.TypeName());
                    w.Key("name"); w.String(s.Name().c_str());
                    w.Key("interval"); WriteFloat(w, s.Interval());
                    WriteProps(w, s, bb);
                    w.EndObject();
                }
                w.EndArray();
            }
            if (n.ChildCount() > 0) {
                w.Key("children");
                w.StartArray();
                for (int i = 0; i < n.ChildCount(); ++i) WriteNode(w, n.ChildAt(i), bb);
                w.EndArray();
            }
            w.EndObject();
        }

        // ---- 読み込み ----
        // 最初のエラーだけを覚える（どこの何か、が分かる文にする）
        struct LoadState {
            const BTNodeRegistry& registry;
            const Blackboard& bb;
            std::string error;
            bool lenient = false;       // エディタ用（AI-7b-2）：キーが無い・合わないは、キーを空のまま読み続ける
            std::string warning;        // lenient のときの、最初の「作りかけ」の理由
            bool Fail(const std::string& path, const std::string& what)
            {
                if (error.empty()) error = path + ": " + what;
                return false;
            }
            void Warn(const std::string& path, const std::string& what)
            {
                if (warning.empty()) warning = path + ": " + what;
            }
        };

        // 設定値を JSON のオブジェクトから読む。ファイルに無い設定値は、初めの値のまま
        class ReadVisitor : public BTPropertyVisitor {
        public:
            ReadVisitor(const rj::Value* props, LoadState& st, std::string path) : props(props), st(st), path(std::move(path)) {}
            void Float(const char* name, float& value) override
            {
                if (const rj::Value* v = Get(name)) {
                    if (v->IsNumber()) value = static_cast<float>(v->GetDouble());
                    else Bad(name, "a number");
                }
            }
            void Int(const char* name, int& value) override
            {
                if (const rj::Value* v = Get(name)) {
                    if (v->IsInt()) value = v->GetInt();
                    else Bad(name, "an integer");
                }
            }
            void Bool(const char* name, bool& value) override
            {
                if (const rj::Value* v = Get(name)) {
                    if (v->IsBool()) value = v->GetBool();
                    else Bad(name, "true or false");
                }
            }
            void Enum(const char* name, int& value, const char* const* names, int count) override
            {
                const rj::Value* v = Get(name);
                if (!v) return;
                if (v->IsString()) {
                    for (int i = 0; i < count; ++i)
                        if (std::string(names[i]) == v->GetString()) { value = i; return; }
                }
                std::string expected;
                for (int i = 0; i < count; ++i) expected += (i ? ", " : "") + std::string(names[i]);
                st.Fail(path, std::string("property '") + name + "' must be one of: " + expected);
            }
            void Key(const char* name, BlackboardKey& key, unsigned allowedTypes) override
            {
                const rj::Value* v = Get(name);
                if (!v || !v->IsString() || v->GetStringLength() == 0) {
                    KeyProblem(key, std::string("property '") + name + "' needs a blackboard key name");
                    return;
                }
                const BlackboardKey k = st.bb.FindKey(v->GetString());
                if (!k.IsValid()) {
                    KeyProblem(key, std::string("property '") + name + "': unknown blackboard key '" + v->GetString() + "'");
                    return;
                }
                const unsigned type = static_cast<unsigned>(st.bb.KeyType(k.index));
                if (allowedTypes != 0 && (allowedTypes & (1u << type)) == 0) {
                    std::string expected;
                    for (unsigned t = 0; t < 5; ++t)
                        if (allowedTypes & (1u << t)) expected += (expected.empty() ? "" : " or ") + std::string(kKeyTypeNames[t]);
                    KeyProblem(key, std::string("property '") + name + "': key '" + v->GetString() + "' is " + kKeyTypeNames[type]
                        + ", but this needs " + expected);
                    return;
                }
                key = k;
            }
        private:
            // キーが無い・合わない：ゲーム用はエラー、エディタ用（lenient）はキーを空にして読み続ける（作りかけの木も開けるように）
            void KeyProblem(BlackboardKey& key, const std::string& what)
            {
                if (!st.lenient) { st.Fail(path, what); return; }
                key = BlackboardKey{};
                st.Warn(path, what);
            }
            const rj::Value* Get(const char* name) const
            {
                if (!props) return nullptr;
                auto it = props->FindMember(name);
                return (it != props->MemberEnd()) ? &it->value : nullptr;
            }
            void Bad(const char* name, const char* expected) { st.Fail(path, std::string("property '") + name + "' must be " + expected); }

            const rj::Value* props;
            LoadState& st;
            std::string path;
        };

        const rj::Value* Member(const rj::Value& obj, const char* name)
        {
            auto it = obj.FindMember(name);
            return (it != obj.MemberEnd()) ? &it->value : nullptr;
        }

        // "props" を読む（無ければ全部初めの値のまま。オブジェクトでなければエラー）
        template <class T> bool ReadProps(const rj::Value& obj, T& element, LoadState& st, const std::string& path)
        {
            const rj::Value* props = Member(obj, "props");
            if (props && !props->IsObject()) return st.Fail(path, "'props' must be an object");
            ReadVisitor v(props, st, path);
            element.VisitProperties(v);
            return st.error.empty();
        }

        // "type" を読む（無い・文字でなければエラー）
        bool ReadType(const rj::Value& obj, std::string& type, LoadState& st, const std::string& path)
        {
            if (!obj.IsObject()) return st.Fail(path, "must be an object");
            const rj::Value* t = Member(obj, "type");
            if (!t || !t->IsString()) return st.Fail(path, "'type' is missing");
            type = t->GetString();
            return true;
        }

        // 種類の名前が表に無い・種類違いのときの文
        std::string UnknownTypeText(const BTNodeRegistry& reg, const std::string& type, const char* wanted)
        {
            if (const BTNodeTypeInfo* info = reg.Find(type)) {
                const char* kind = (info->kind == BTElementKind::Node) ? "node" : (info->kind == BTElementKind::Decorator) ? "decorator" : "service";
                return "'" + type + "' is a " + kind + ", not a " + wanted;
            }
            return std::string("unknown ") + wanted + " type '" + type + "'";
        }

        std::string ReadName(const rj::Value& obj)
        {
            const rj::Value* n = Member(obj, "name");
            return (n && n->IsString()) ? std::string(n->GetString()) : std::string();
        }

        std::unique_ptr<BTNode> ReadNode(const rj::Value& obj, LoadState& st, const std::string& path)
        {
            std::string type;
            if (!ReadType(obj, type, st, path)) return nullptr;
            const std::string here = path + " (" + type + ")";
            std::unique_ptr<BTNode> node = st.registry.CreateNode(type);
            if (!node) { st.Fail(path, UnknownTypeText(st.registry, type, "node")); return nullptr; }
            node->SetName(ReadName(obj));
            {   // エディタ上の箱の位置（版 2。無ければ位置なし＝エディタが自動で並べる）
                const rj::Value* x = Member(obj, "x");
                const rj::Value* y = Member(obj, "y");
                if (x && y) {
                    if (!x->IsNumber() || !y->IsNumber()) { st.Fail(here, "'x' and 'y' must be numbers"); return nullptr; }
                    node->SetEditorPos(static_cast<float>(x->GetDouble()), static_cast<float>(y->GetDouble()));
                }
            }
            if (!ReadProps(obj, *node, st, here)) return nullptr;

            // Decorator
            if (const rj::Value* decs = Member(obj, "decorators")) {
                if (!decs->IsArray()) { st.Fail(here, "'decorators' must be an array"); return nullptr; }
                for (rj::SizeType i = 0; i < decs->Size(); ++i) {
                    const rj::Value& d = (*decs)[i];
                    const std::string dpath = path + "/decorators[" + std::to_string(i) + "]";
                    std::string dtype;
                    if (!ReadType(d, dtype, st, dpath)) return nullptr;
                    std::unique_ptr<BTDecorator> dec = st.registry.CreateDecorator(dtype);
                    if (!dec) { st.Fail(dpath, UnknownTypeText(st.registry, dtype, "decorator")); return nullptr; }
                    const std::string dhere = dpath + " (" + dtype + ")";
                    dec->SetName(ReadName(d));
                    if (const rj::Value* a = Member(d, "abort")) {
                        int mode = -1;
                        if (a->IsString())
                            for (int m = 0; m < 4; ++m) if (std::string(kAbortNames[m]) == a->GetString()) mode = m;
                        if (mode < 0) { st.Fail(dhere, "'abort' must be one of: None, Self, LowerPriority, Both"); return nullptr; }
                        dec->SetAbortMode(static_cast<BTAbortMode>(mode));
                    }
                    if (const rj::Value* inv = Member(d, "inverse")) {
                        if (!inv->IsBool()) { st.Fail(dhere, "'inverse' must be true or false"); return nullptr; }
                        dec->SetInversed(inv->GetBool());
                    }
                    if (!ReadProps(d, *dec, st, dhere)) return nullptr;
                    node->AddDecorator(std::move(dec));
                }
            }

            // Service
            if (const rj::Value* svcs = Member(obj, "services")) {
                if (!svcs->IsArray()) { st.Fail(here, "'services' must be an array"); return nullptr; }
                for (rj::SizeType i = 0; i < svcs->Size(); ++i) {
                    const rj::Value& s = (*svcs)[i];
                    const std::string spath = path + "/services[" + std::to_string(i) + "]";
                    std::string stype;
                    if (!ReadType(s, stype, st, spath)) return nullptr;
                    std::unique_ptr<BTService> svc = st.registry.CreateService(stype);
                    if (!svc) { st.Fail(spath, UnknownTypeText(st.registry, stype, "service")); return nullptr; }
                    const std::string shere = spath + " (" + stype + ")";
                    svc->SetName(ReadName(s));
                    if (const rj::Value* iv = Member(s, "interval")) {
                        if (!iv->IsNumber() || iv->GetDouble() < 0.0) { st.Fail(shere, "'interval' must be a number (0 or more)"); return nullptr; }
                        svc->SetInterval(static_cast<float>(iv->GetDouble()));
                    }
                    if (!ReadProps(s, *svc, st, shere)) return nullptr;
                    node->AddService(std::move(svc));
                }
            }

            // 子（子を持てるノードだけ）
            if (const rj::Value* kids = Member(obj, "children")) {
                if (!kids->IsArray()) { st.Fail(here, "'children' must be an array"); return nullptr; }
                if (kids->Size() > 0) {
                    BTComposite* comp = dynamic_cast<BTComposite*>(node.get());
                    if (!comp) { st.Fail(here, "this node cannot have children"); return nullptr; }
                    for (rj::SizeType i = 0; i < kids->Size(); ++i) {
                        std::unique_ptr<BTNode> child = ReadNode((*kids)[i], st, path + "/children[" + std::to_string(i) + "]");
                        if (!child) return nullptr;
                        comp->AddChild(std::move(child));
                    }
                }
            }
            return node;
        }

        std::shared_ptr<BehaviorTree> FailLoad(std::string* error, const std::string& what)
        {
            if (error) *error = what;
            return nullptr;
        }

    } // namespace

    std::string BehaviorTreePathFromName(const std::string& nameOrPath)
    {
        if (nameOrPath.empty()) return nameOrPath;
        const bool looksLikePath = nameOrPath.find('/') != std::string::npos
            || nameOrPath.find('\\') != std::string::npos
            || nameOrPath.find(".json") != std::string::npos;
        if (looksLikePath) return nameOrPath;
        return std::string(kAssetRoot) + "/AI/" + nameOrPath + ".bt.json";
    }

    std::string BehaviorTreeToJson(const BehaviorTree& tree)
    {
        rj::StringBuffer sb;
        Writer w(sb);
        w.SetIndent(' ', 2);
        const Blackboard& bb = tree.BlackboardTemplate();
        w.StartObject();
        w.Key("version"); w.Int(kBehaviorTreeFileVersion);
        w.Key("name"); w.String(tree.Name().c_str());
        w.Key("blackboard");
        w.StartArray();
        for (int i = 0; i < bb.KeyCount(); ++i) {
            w.StartObject();
            w.Key("name"); w.String(bb.KeyName(i).c_str());
            w.Key("type"); w.String(kKeyTypeNames[static_cast<int>(bb.KeyType(i))]);
            w.EndObject();
        }
        w.EndArray();
        w.Key("root");
        if (tree.Root()) WriteNode(w, *tree.Root(), bb);
        else w.Null();
        w.EndObject();
        return std::string(sb.GetString(), sb.GetSize()) + "\n";
    }

    bool SaveBehaviorTree(const BehaviorTree& tree, const std::string& path, std::string* error)
    {
        if (path.empty()) { if (error) *error = "path is empty"; return false; }
        std::error_code ec;
        const std::filesystem::path parent = std::filesystem::path(path).parent_path();
        if (!parent.empty()) std::filesystem::create_directories(parent, ec);
        std::ofstream ofs(path, std::ios::binary);
        if (!ofs) { if (error) *error = "cannot open '" + path + "' for writing"; return false; }
        const std::string json = BehaviorTreeToJson(tree);
        ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
        return static_cast<bool>(ofs);
    }

    std::shared_ptr<BehaviorTree> BehaviorTreeFromJson(const std::string& json, std::string* error, bool allowIncomplete)
    {
        // 先頭の BOM（メモ帳などで保存したとき）は読み飛ばす
        const char* text = json.c_str();
        if (json.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB
            && static_cast<unsigned char>(text[2]) == 0xBF) text += 3;

        rj::Document doc;
        doc.Parse(text);
        if (doc.HasParseError())
            return FailLoad(error, std::string("JSON error at offset ") + std::to_string(doc.GetErrorOffset()) + ": "
                + rj::GetParseError_En(doc.GetParseError()));
        if (!doc.IsObject()) return FailLoad(error, "the file must be a JSON object");

        // 版：新しすぎるファイル（このエンジンより後の形）は読まない
        const rj::Value* ver = Member(doc, "version");
        if (!ver || !ver->IsInt()) return FailLoad(error, "'version' is missing");
        if (ver->GetInt() < 1 || ver->GetInt() > kBehaviorTreeFileVersion)
            return FailLoad(error, "unsupported version " + std::to_string(ver->GetInt()) + " (this engine reads 1.." + std::to_string(kBehaviorTreeFileVersion) + ")");

        auto tree = std::make_shared<BehaviorTree>(ReadName(doc));

        // Blackboard のキー（ノードの設定値が名前で引くので、先に読む）
        Blackboard& bb = tree->BlackboardTemplate();
        if (const rj::Value* keys = Member(doc, "blackboard")) {
            if (!keys->IsArray()) return FailLoad(error, "'blackboard' must be an array");
            for (rj::SizeType i = 0; i < keys->Size(); ++i) {
                const rj::Value& k = (*keys)[i];
                const std::string kpath = "blackboard[" + std::to_string(i) + "]";
                const rj::Value* kn = k.IsObject() ? Member(k, "name") : nullptr;
                const rj::Value* kt = k.IsObject() ? Member(k, "type") : nullptr;
                if (!kn || !kn->IsString() || kn->GetStringLength() == 0 || !kt || !kt->IsString())
                    return FailLoad(error, kpath + ": needs 'name' and 'type'");
                int type = -1;
                for (int t = 0; t < 5; ++t) if (std::string(kKeyTypeNames[t]) == kt->GetString()) type = t;
                if (type < 0) return FailLoad(error, kpath + ": 'type' must be one of: Bool, Int, Float, Vector, Entity");
                if (bb.FindKey(kn->GetString()).IsValid()) return FailLoad(error, kpath + ": duplicate key '" + kn->GetString() + "'");
                bb.AddKey(kn->GetString(), static_cast<BlackboardKeyType>(type));
            }
        }

        // ノードの木（エディタ用は、根が無い木＝作り始め も読む）
        const rj::Value* root = Member(doc, "root");
        if (!root || root->IsNull()) {
            if (!allowIncomplete) return FailLoad(error, "'root' is missing");
            tree->Finalize(error);          // 根が無いので false（理由が error に入る）。木は返す
            return tree;
        }
        LoadState st{ GetBTNodeRegistry(), bb, {}, allowIncomplete, {} };
        std::unique_ptr<BTNode> rootNode = ReadNode(*root, st, "root");
        if (!rootNode) return FailLoad(error, st.error);
        tree->SetRootNode(std::move(rootNode));

        // 番号・memory の場所を決め、形を確かめる（SimpleParallel の子の数など）。
        // エディタ用は、形が正しくなくても木を返す（番号は付いているので描ける。error に理由）
        std::string why;
        if (!tree->Finalize(&why)) {
            if (!allowIncomplete) return FailLoad(error, why);
            if (error) *error = why;
            return tree;
        }
        if (error) *error = st.warning;     // ゲーム用は空。エディタ用は、空にしたキーがあればその理由
        return tree;
    }

    std::shared_ptr<BehaviorTree> LoadBehaviorTree(const std::string& path, std::string* error, bool allowIncomplete)
    {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs) return FailLoad(error, "cannot open '" + path + "'");
        const std::string json((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        std::string why;
        std::shared_ptr<BehaviorTree> tree = BehaviorTreeFromJson(json, &why, allowIncomplete);
        if (error) *error = tree ? why : path + ": " + why;
        if (tree) tree->SetSourcePath(path);        // どのファイルから読んだか（エディタが出す。AI-7a）
        return tree;
    }

} // namespace uel
