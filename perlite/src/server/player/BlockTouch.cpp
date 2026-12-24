#include "server/player/BlockTouch.hpp"

#include "world/actor/BlockShape.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <string>

namespace perlin::server {
    uint32_t BlockTouches::Resolve(uint16_t block) {
        const std::string name = BlockRegistry::Instance().Name(block);
        const auto any = [&](std::initializer_list<const char*> parts) {
            return std::ranges::any_of(parts, [&](const char* part) {
                return name.contains(part);
            });
        };
        const bool campfire = any({"campfire"}), soulCampfire = any({"soul_campfire"});
        const bool open =
            any({"glass", "leaves", "slab", "stairs", "fence", "door", "wall", "pane", "chest"});
        uint32_t out = 0;
        const auto add = [&](touch::Flag flag, bool on) {
            out |= on ? flag : 0u;
        };
        add(touch::Water, any({"water"}));
        add(touch::Bubbles, any({"bubble_column"}));
        add(touch::Lava, any({"lava"}));
        add(touch::Fire, any({"fire"}) && !campfire);
        add(touch::Campfire, campfire && !soulCampfire);
        add(touch::SoulCampfire, soulCampfire);
        add(touch::Cactus, any({"cactus"}));
        add(touch::BerryBush, any({"sweet_berry_bush"}));
        add(touch::Magma, any({"magma"}));
        add(touch::Suffocates,
            block != BlockRegistry::kAir && BlockSolid(block) && !BlockLiquid(block) && !open);
        add(touch::HoldsUp, any({"ladder", "vine", "scaffolding", "web", "powder_snow", "sweet_berry"}));
        add(touch::Cushion, any({"hay_block", "honey_block"}));
        add(touch::Bouncy, any({"slime"}));
        add(touch::Bed, any({"_bed"}) || name == "minecraft:bed");
        add(touch::BreaksFall, any({"powder_snow", "water", "cobweb", ":web"}));
        add(touch::Spikes, any({"pointed_dripstone"}));
        return out;
    }
}
