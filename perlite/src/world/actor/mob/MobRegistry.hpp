#pragma once
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/mob/VanillaEntities.hpp"

#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::server {

    enum class MobCategory { Passive, Neutral, Hostile, Boss, Other };

    struct MobType {
        MobDef def;
        MobCategory category = MobCategory::Passive;
        std::vector<VanillaSize> sizes; // size classes from the behavior pack (slime, magma cube)
        VanillaBrain brain;
        std::vector<int> variants; // appearance variants picked at spawn (rabbit coats)
    };

    class MobRegistry {
    public:
        static MobRegistry& Instance();

        const MobType& Add(const MobDef& def, MobCategory category);
        void Alias(std::string_view alias, std::string_view identifier);
        // A content mod's entity built on a vanilla one (its behaviour, category and sizes), with
        // overrides. Null when the base is unknown.
        const MobType* AddContent(const std::string& id, const std::string& base, const std::string& wireId,
                                  float health, float width, float height, float speed, float attack);
        const MobType* Find(std::string_view identifier) const;
        const MobType* TypeOf(const MobDef* def) const;
        const std::deque<MobType>& All() const {
            return types;
        }
        void ClearContent();
        // Updates every registered mob from the vanilla behavior pack. Returns how many matched.
        size_t ApplyVanilla(const VanillaEntities& vanilla);

    private:
        MobRegistry();
        std::deque<MobType> types;
        size_t vanillaCount = 0;
        std::unordered_map<std::string, size_t> byId;
        std::unordered_map<std::string, std::string> aliases;
    };

    void RegisterVanillaMobs(MobRegistry& registry);
}
