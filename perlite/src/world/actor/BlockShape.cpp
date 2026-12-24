#include "world/actor/BlockShape.hpp"

#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <atomic>
#include <initializer_list>
#include <mutex>
#include <string>
#include <vector>

namespace perlin::server {
    namespace {
        enum : uint8_t { kKnown = 1, kSolid = 2, kLiquid = 4, kHarmful = 8, kSeenThrough = 16 };

        bool containsAny(const std::string& name, std::initializer_list<const char*> parts) {
            return std::ranges::any_of(parts, [&](const char* part) {
                return name.contains(part);
            });
        }

        // The traits of a block by its name, kept by id. Threads that trace blasts may fill the same id
        // with the same value.
        uint8_t shapeOf(uint16_t id) {
            static std::atomic<uint8_t> cache[0x10000] = {};
            if (const uint8_t known = cache[id].load(std::memory_order_relaxed))
                return known;
            const std::string& n = BlockRegistry::Instance().Name(id);
            uint8_t shape = kKnown;
            if (containsAny(n, {"lava", "fire", "cactus", "magma"}))
                shape |= kHarmful;
            if (containsAny(n, {"glass", "leaves", "fence", "bars", "slab", "stairs"}))
                shape |= kSeenThrough;
            if (n.contains("water") || n.contains("lava")) {
                shape |= kLiquid;
            } else if (id != 0 && !n.ends_with(":air")) {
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
                if (!pass)
                    shape |= kSolid;
            }
            cache[id].store(shape, std::memory_order_relaxed);
            return shape;
        }
    }

    bool BlockSolid(uint16_t id) {
        return shapeOf(id) & kSolid;
    }

    bool BlockLiquid(uint16_t id) {
        return shapeOf(id) & kLiquid;
    }

    bool BlockHarmful(uint16_t id) {
        return shapeOf(id) & kHarmful;
    }

    bool BlockSeenThrough(uint16_t id) {
        return shapeOf(id) & kSeenThrough;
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
