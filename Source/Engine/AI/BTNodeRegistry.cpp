#include "Engine/AI/BTNodeRegistry.h"
#include "Engine/AI/BTNodes.h"

namespace uel {

    void BTNodeRegistry::Add(BTNodeTypeInfo info)
    {
        if (Find(info.typeName)) return;        // 2‰ñ“o˜^‚µ‚Ä‚à1‚Â‚¾‚¯
        types.push_back(std::move(info));
    }

    const BTNodeTypeInfo* BTNodeRegistry::Find(const std::string& typeName) const
    {
        for (const BTNodeTypeInfo& t : types)
            if (t.typeName == typeName) return &t;
        return nullptr;
    }

    std::unique_ptr<BTNode> BTNodeRegistry::CreateNode(const std::string& typeName) const
    {
        const BTNodeTypeInfo* t = Find(typeName);
        return (t && t->kind == BTElementKind::Node && t->makeNode) ? t->makeNode() : nullptr;
    }

    std::unique_ptr<BTDecorator> BTNodeRegistry::CreateDecorator(const std::string& typeName) const
    {
        const BTNodeTypeInfo* t = Find(typeName);
        return (t && t->kind == BTElementKind::Decorator && t->makeDecorator) ? t->makeDecorator() : nullptr;
    }

    std::unique_ptr<BTService> BTNodeRegistry::CreateService(const std::string& typeName) const
    {
        const BTNodeTypeInfo* t = Find(typeName);
        return (t && t->kind == BTElementKind::Service && t->makeService) ? t->makeService() : nullptr;
    }

    BTNodeRegistry& GetBTNodeRegistry()
    {
        static BTNodeRegistry registry = [] {
            BTNodeRegistry r;
            RegisterBuiltinBTNodes(r);
            return r;
            }();
        return registry;
    }

} // namespace uel
