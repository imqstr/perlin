#include "world/actor/mob/MobRegistry.hpp"

namespace perlin::server {

    MobRegistry& MobRegistry::Instance() {
        static MobRegistry registry;
        return registry;
    }

    MobRegistry::MobRegistry() {
        RegisterVanillaMobs(*this);
        Alias("minecraft:villager", "minecraft:villager_v2");
        Alias("minecraft:zombie_villager", "minecraft:zombie_villager_v2");
        Alias("minecraft:zombified_piglin", "minecraft:zombie_pigman");
        Alias("minecraft:evoker", "minecraft:evocation_illager");
        Alias("minecraft:tropical_fish", "minecraft:tropicalfish");
        vanillaCount = types.size();
    }

    void MobRegistry::ClearContent() {
        while (types.size() > vanillaCount) {
            byId.erase(types.back().def.id);
            types.pop_back();
        }
    }

    const MobType& MobRegistry::Add(const MobDef& def, MobCategory category) {
        if (const auto it = byId.find(def.id); it != byId.end()) {
            MobType& existing = types[it->second];
            existing.def = def;
            existing.category = category;
            return existing;
        }
        byId.emplace(def.id, types.size());
        types.push_back({def, category});
        return types.back();
    }

    size_t MobRegistry::ApplyVanilla(const VanillaEntities& vanilla) {
        size_t matched = 0;
        for (MobType& type : types) {
            const VanillaEntity* v = vanilla.Get(type.def.id);
            if (!v)
                continue;
            matched++;
            if (v->width > 0 && v->height > 0) {
                type.def.width = v->width;
                type.def.height = v->height;
            }
            if (v->health > 0)
                type.def.health = v->health;
            if (v->speed > 0)
                type.def.speed = v->speed;
            if (v->damage >= 0)
                type.def.damage = v->damage;
            type.def.scale = v->scale > 0 ? v->scale : 1.0f;
            type.def.babyScale = v->babyScale;
            type.def.babyWidth = v->babyWidth;
            type.def.babyHeight = v->babyHeight;
            type.brain = v->brain;
            type.sizes = v->sizes;
            type.variants = v->variants;
        }
        return matched;
    }

    void MobRegistry::Alias(std::string_view alias, std::string_view identifier) {
        aliases[std::string(alias)] = std::string(identifier);
    }

    const MobType* MobRegistry::Find(std::string_view identifier) const {
        std::string want(identifier);
        if (!want.contains(':'))
            want = "minecraft:" + want;
        if (const auto a = aliases.find(want); a != aliases.end())
            want = a->second;
        const auto it = byId.find(want);
        return it == byId.end() ? nullptr : &types[it->second];
    }

    const MobType* MobRegistry::TypeOf(const MobDef* def) const {
        if (!def)
            return nullptr;
        const auto it = byId.find(def->id);
        return it == byId.end() || &types[it->second].def != def ? nullptr : &types[it->second];
    }

    const MobType* MobRegistry::AddContent(const std::string& id, const std::string& base,
                                           const std::string& wireId, float health, float width, float height,
                                           float speed, float attack) {
        const MobType* from = Find(base);
        if (!from || id.empty() || id.starts_with("minecraft:"))
            return nullptr;
        static std::deque<std::string> names; // the strings the defs point at live as long as the program
        MobDef def = from->def;
        def.id = names.emplace_back(id).c_str();
        def.baseId = from->def.id;
        def.flags &= ~mobflag::Dragon; // only the real one knows the island
        def.wireId = names.emplace_back(wireId.empty() ? std::string(from->def.id) : wireId).c_str();
        if (health > 0)
            def.health = health;
        if (width > 0)
            def.width = width;
        if (height > 0)
            def.height = height;
        if (speed > 0)
            def.speed = speed;
        if (attack > 0)
            def.damage = attack;
        const MobType& added = Add(def, from->category);
        const_cast<MobType&>(added).brain = from->brain;
        const_cast<MobType&>(added).sizes = from->sizes;
        const_cast<MobType&>(added).variants = from->variants;
        return &added;
    }

    const MobDef* FindMob(const char* identifier) {
        const MobType* type = MobRegistry::Instance().Find(identifier);
        return type ? &type->def : nullptr;
    }
}
