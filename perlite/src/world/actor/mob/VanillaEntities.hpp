#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace perlin::server {

    // Native mob metadata. The external-file parser is retained for offline comparison tools;
    // normal server startup uses independently authored built-in values.
    struct VanillaSize {
        int variant = 0; // the "minecraft:variant" the client draws the size from (slimes: 1, 2, 4)
        float width = 0, height = 0;
        float health = 0;  // 0: the mob's normal health
        float damage = -1; // -1: the mob's normal attack damage
    };

    struct VanillaRangedAttack {
        float radius = 0;
        int minTicks = 0, maxTicks = 0;
    };
    struct VanillaBrain {
        float playerRange = 0;
        int forgetTicks = -1;
        bool mustSee = true;
        float strollSpeed = 1;
        int strollInterval = 0;
        float meleeReach = 1, meleeSpeed = 1;
        int meleeCooldown = 20;
        float swellStart = 2.5f, swellStop = 6;
        int fuseTicks = 30;
        VanillaRangedAttack ranged, hardRanged;
    };

    struct VanillaAnimal {
        struct Food {
            std::string item;
            float amount = 0;
        };
        int growTicks = 0;
        int loveTicks = 600, breedCooldown = 6000;
        bool requireTame = false, requireFullHealth = false, allowSitting = false;
        bool goldenDandelion = false;
        float tameChance = 0, tameHealth = 0;
        std::vector<Food> feed, heal;
        std::vector<std::string> breed, tame;
    };

    struct VanillaEntity {
        std::string identifier;
        float width = 0, height = 0;         // adult collision box (0: not given)
        float scale = 1;                     // adult "minecraft:scale"
        float babyWidth = 0, babyHeight = 0; // baby collision box (0: half the adult box)
        float babyScale = 0;                 // baby "minecraft:scale" (0: not given)
        float health = 0;                    // max health (0: not given)
        float speed = 0;                     // "minecraft:movement" (0: not given)
        float damage = -1;                   // "minecraft:attack" damage (-1: not given)
        VanillaBrain brain;
        VanillaAnimal animal;
        std::vector<VanillaSize> sizes; // size classes (slime, magma cube)
        std::vector<int> variants;      // appearance variants picked at spawn (rabbit coats)
    };

    class VanillaEntities {
    public:
        static VanillaEntities& Instance();

        // Reads every entity file under <dir>/entities. Returns how many were read.
        size_t Load(const std::string& behaviorPackDir);
        size_t LoadBuiltin();

        const VanillaEntity* Get(const std::string& identifier) const;
        size_t Count() const {
            return entities.size();
        }

        // Parses one entity file (exposed for tests). False when it is not an entity.
        static bool ParseEntity(const std::string& text, VanillaEntity& out);

    private:
        std::unordered_map<std::string, VanillaEntity> entities;
    };
}
