#pragma once
#include "Engine/AI/BehaviorTree.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace uel {

    // Behavior Tree のノードの種類の表（AI-6。UE でクラスの名前から UClass を引いてノードを作るのに当たる）。
    // ファイルに書いてある種類の名前（"Selector" など）から、そのノード・Decorator・Service を作る。
    // AI-7 のエディタは、この表の一覧を「ノードを足す」メニューに出す。
    //
    // 登録は明示的に行う（RegisterBuiltinBTNodes・RegisterAllyBTNodes）。ほかのファイルの static 変数の初期化で
    // 自動で登録する方法もあるが、初期化の順番が決まらず、リンカに捨てられることもあるので使わない。
    enum class BTElementKind : std::uint8_t { Node, Decorator, Service };

    struct BTNodeTypeInfo {
        std::string   typeName;         // TypeName() の文字列（ファイルに書く名前）
        BTElementKind kind = BTElementKind::Node;
        bool          composite = false;  // 子を持てるノード（BTComposite の仲間）
        std::string   description;      // エディタに出す説明（日本語。u8"..."）
        std::function<std::unique_ptr<BTNode>()>      makeNode;
        std::function<std::unique_ptr<BTDecorator>()> makeDecorator;
        std::function<std::unique_ptr<BTService>()>   makeService;
    };

    class BTNodeRegistry {
    public:
        // 種類を登録する。種類の名前はクラスの TypeName() から取る（1か所で決まる）。同じ名前がもうあれば何もしない
        template <class T> void RegisterNode(const char* description = "")
        {
            T probe;
            Add(BTNodeTypeInfo{ probe.TypeName(), BTElementKind::Node, dynamic_cast<BTComposite*>(&probe) != nullptr, description,
                [] { return std::unique_ptr<BTNode>(std::make_unique<T>()); }, nullptr, nullptr });
        }
        template <class T> void RegisterDecorator(const char* description = "")
        {
            T probe;
            Add(BTNodeTypeInfo{ probe.TypeName(), BTElementKind::Decorator, false, description,
                nullptr, [] { return std::unique_ptr<BTDecorator>(std::make_unique<T>()); }, nullptr });
        }
        template <class T> void RegisterService(const char* description = "")
        {
            T probe;
            Add(BTNodeTypeInfo{ probe.TypeName(), BTElementKind::Service, false, description,
                nullptr, nullptr, [] { return std::unique_ptr<BTService>(std::make_unique<T>()); } });
        }

        // 種類の名前から作る（知らない名前・種類違いなら nullptr）
        std::unique_ptr<BTNode>      CreateNode(const std::string& typeName) const;
        std::unique_ptr<BTDecorator> CreateDecorator(const std::string& typeName) const;
        std::unique_ptr<BTService>   CreateService(const std::string& typeName) const;

        const BTNodeTypeInfo* Find(const std::string& typeName) const;
        const std::vector<BTNodeTypeInfo>& Types() const { return types; }

    private:
        void Add(BTNodeTypeInfo info);
        std::vector<BTNodeTypeInfo> types;      // 数十個なので、名前で順に探す（読み込むときだけ使う。毎フレームは使わない）
    };

    // アプリで1つの表。最初に呼ばれたときに基本のノード（Selector・Sequence・SimpleParallel・Wait・Blackboard）を登録する。
    // ゲームのノード（AI 仲間など）は、使う側が自分で登録する（RegisterAllyBTNodes）
    BTNodeRegistry& GetBTNodeRegistry();

} // namespace uel
