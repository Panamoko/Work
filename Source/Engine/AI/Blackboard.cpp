#include "Engine/AI/Blackboard.h"
#include <cassert>

namespace uel {

    const char* BlackboardKeyTypeName(BlackboardKeyType type)
    {
        switch (type) {
        case BlackboardKeyType::Bool:   return "Bool";
        case BlackboardKeyType::Int:    return "Int";
        case BlackboardKeyType::Float:  return "Float";
        case BlackboardKeyType::Vector: return "Vector";
        case BlackboardKeyType::Entity: return "Entity";
        }
        return "?";
    }

    BlackboardKey Blackboard::AddKey(const char* name, BlackboardKeyType type)
    {
        const BlackboardKey found = FindKey(name);
        if (found.IsValid()) {
            assert(entries[found.index].type == type && "Blackboard: same key name with a different type");
            return (entries[found.index].type == type) ? found : BlackboardKey{};
        }
        Entry en;
        en.name = name;
        en.type = type;
        entries.push_back(en);
        return BlackboardKey{ static_cast<int>(entries.size()) - 1 };
    }

    BlackboardKey Blackboard::FindKey(const char* name) const
    {
        for (int i = 0; i < KeyCount(); ++i)
            if (entries[i].name == name) return BlackboardKey{ i };
        return BlackboardKey{};
    }

    // ---- キーの一覧を直す（AI-7b-2。エディタだけが使う）----
    bool Blackboard::RenameKey(int index, const std::string& name)
    {
        if (index < 0 || index >= KeyCount() || name.empty()) return false;
        const BlackboardKey other = FindKey(name.c_str());
        if (other.IsValid() && other.index != index) return false;
        entries[index].name = name;
        return true;
    }

    void Blackboard::SetKeyType(int index, BlackboardKeyType type)
    {
        if (index < 0 || index >= KeyCount()) return;
        Entry fresh;
        fresh.name = entries[index].name;
        fresh.type = type;
        entries[index] = fresh;
    }

    void Blackboard::RemoveKey(int index)
    {
        if (index < 0 || index >= KeyCount()) return;
        entries.erase(entries.begin() + index);
    }

    Blackboard::Entry* Blackboard::Writable(BlackboardKey key, BlackboardKeyType type)
    {
        if (!key.IsValid() || key.index >= KeyCount()) return nullptr;
        Entry& en = entries[key.index];
        assert(en.type == type && "Blackboard: wrong value type for this key");
        return (en.type == type) ? &en : nullptr;
    }

    const Blackboard::Entry* Blackboard::Readable(BlackboardKey key, BlackboardKeyType type) const
    {
        if (!key.IsValid() || key.index >= KeyCount()) return nullptr;
        const Entry& en = entries[key.index];
        assert(en.type == type && "Blackboard: wrong value type for this key");
        return (en.type == type) ? &en : nullptr;
    }

    // ---- 書く：値が変わったときだけ「変わった回数」を増やす ----
    void Blackboard::SetBool(BlackboardKey key, bool value)
    {
        if (Entry* en = Writable(key, BlackboardKeyType::Bool)) if (en->b != value) { en->b = value; ++en->changes; }
    }
    void Blackboard::SetInt(BlackboardKey key, int value)
    {
        if (Entry* en = Writable(key, BlackboardKeyType::Int)) if (en->i != value) { en->i = value; ++en->changes; }
    }
    void Blackboard::SetFloat(BlackboardKey key, float value)
    {
        if (Entry* en = Writable(key, BlackboardKeyType::Float)) if (en->f != value) { en->f = value; ++en->changes; }
    }
    void Blackboard::SetVector(BlackboardKey key, const DirectX::XMFLOAT3& value)
    {
        if (Entry* en = Writable(key, BlackboardKeyType::Vector))
            if (en->v.x != value.x || en->v.y != value.y || en->v.z != value.z) { en->v = value; ++en->changes; }
    }
    void Blackboard::SetEntity(BlackboardKey key, EntityId value)
    {
        if (Entry* en = Writable(key, BlackboardKeyType::Entity)) if (en->e != value) { en->e = value; ++en->changes; }
    }

    // ---- 読む ----
    bool Blackboard::GetBool(BlackboardKey key) const
    {
        const Entry* en = Readable(key, BlackboardKeyType::Bool);
        return en ? en->b : false;
    }
    int Blackboard::GetInt(BlackboardKey key) const
    {
        const Entry* en = Readable(key, BlackboardKeyType::Int);
        return en ? en->i : 0;
    }
    float Blackboard::GetFloat(BlackboardKey key) const
    {
        const Entry* en = Readable(key, BlackboardKeyType::Float);
        return en ? en->f : 0.0f;
    }
    DirectX::XMFLOAT3 Blackboard::GetVector(BlackboardKey key) const
    {
        const Entry* en = Readable(key, BlackboardKeyType::Vector);
        return en ? en->v : DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f };
    }
    EntityId Blackboard::GetEntity(BlackboardKey key) const
    {
        const Entry* en = Readable(key, BlackboardKeyType::Entity);
        return en ? en->e : EntityId{};
    }

    std::uint32_t Blackboard::GetChangeCount(BlackboardKey key) const
    {
        if (!key.IsValid() || key.index >= KeyCount()) return 0;
        return entries[key.index].changes;
    }

} // namespace uel
