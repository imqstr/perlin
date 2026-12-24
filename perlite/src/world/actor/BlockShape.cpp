#include "world/actor/BlockShape.hpp"

#include "world/level/block/Blocks.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace perlin::server {
    namespace {
        struct Shape {
            bool solid = false;
            bool liquid = false;
        };

        Shape shapeOf(uint16_t id) {
            // One byte per block id: 0 unknown, 1 passable, 2 solid, 3 liquid. Threads that trace blasts
            // may fill the same id with the same value.
            static std::atomic<int8_t> cache[0x10000] = {};
            if (const int8_t known = cache[id].load(std::memory_order_relaxed))
                return {known == 2, known == 3};
            const std::string n = BlockRegistry::Instance().Name(id);
            int8_t kind = 1;
            if (id == 0 || n.ends_with(":air"))
                kind = 1;
            else if (n.contains("water") || n.contains("lava"))
                kind = 3;
            else {
                static const char* const passable[] = {
                    "grass",         "fern",          "flower",      "sapling",       "bush",
                    "vine",          "torch",         "rail",        "button",        "pressure_plate",
                    "lever",         "sign",          "banner",      "carpet",        "snow_layer",
                    "seagrass",      "kelp",          "reeds",       "deadbush",      "mushroom",
                    "petals",        "wildflowers",   "leaf_litter", "tulip",         "poppy",
                    "dandelion",     "orchid",        "allium",      "bluet",         "daisy",
                    "lilac",         "peony",         "rose",        "sunflower",     "lichen",
                    "roots",         "dripleaf",      "wheat",       "carrots",       "potatoes",
                    "beetroot",      "cocoa",         "web",         "portal",        "fire",
                    "light_block",   "redstone_wire", "tripwire",    "lily",          "cornflower",
                    "eyeblossom",    "pitcher",       "torchflower", "spore_blossom", "hanging",
                    "structure_void"};
                bool pass = false;
                for (const char* p : passable)
                    if (n.contains(p) && !n.contains("block") && !n.contains("stem")) {
                        pass = true;
                        break;
                    }
                kind = pass ? 1 : 2;
            }
            cache[id].store(kind, std::memory_order_relaxed);
            return {kind == 2, kind == 3};
        }
    }

    bool BlockSolid(uint16_t id) {
        return shapeOf(id).solid;
    }

    bool BlockLiquid(uint16_t id) {
        return shapeOf(id).liquid;
    }

    bool FallsWithGravity(uint16_t id) {
        if (id == 0)
            return false;
        static std::vector<int8_t> memo;
        static std::mutex memoMutex;
        std::lock_guard lock(memoMutex);
        if (id >= memo.size())
            memo.resize(static_cast<size_t>(id) + 1, -1);
        int8_t& v = memo[id];
        if (v < 0) {
            const std::string& name = BlockRegistry::Instance().Name(id);
            v = name == "minecraft:sand" || name == "minecraft:red_sand" || name == "minecraft:gravel" ||
                        name == "minecraft:suspicious_sand" || name == "minecraft:suspicious_gravel" ||
                        name.ends_with("concrete_powder") || name.ends_with("anvil") ||
                        name == "minecraft:dragon_egg"
                    ? 1
                    : 0;
        }
        return v == 1;
    }

    bool FallingFree(uint16_t id) {
        if (id == 0 || BlockLiquid(id))
            return true;
        static std::vector<int8_t> memo;
        static std::mutex memoMutex;
        std::lock_guard lock(memoMutex);
        if (id >= memo.size())
            memo.resize(static_cast<size_t>(id) + 1, -1);
        int8_t& v = memo[id];
        if (v < 0) {
            const std::string& name = BlockRegistry::Instance().Name(id);
            v = name == "minecraft:air" || name == "minecraft:fire" || name == "minecraft:soul_fire" ||
                        name == "minecraft:short_grass" || name == "minecraft:tall_grass" ||
                        name == "minecraft:fern" || name == "minecraft:large_fern" ||
                        name == "minecraft:dead_bush" || name == "minecraft:seagrass" ||
                        name == "minecraft:tall_seagrass" || name == "minecraft:vine" ||
                        name == "minecraft:structure_void" || name == "minecraft:light_block" ||
                        name.ends_with("_air") || name == "minecraft:bush" ||
                        name == "minecraft:short_dry_grass" || name == "minecraft:tall_dry_grass"
                    ? 1
                    : 0;
        }
        return v == 1;
    }
}
