#include "world/actor/system/DragonBlockSystem.hpp"

#include "world/actor/BlockShape.hpp"
#include "world/actor/boss/DragonBody.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace perlin::server::actor {
    namespace {
        // Blocks the dragon does not break (the game's dragon_immune tag).
        bool immune(uint16_t id) {
            static std::vector<int8_t> known(0x10000, -1);
            if (int8_t& answer = known[id]; answer < 0) {
                static constexpr const char* kImmune[] = {"bedrock",
                                                          "end_stone",
                                                          "obsidian",
                                                          "crying_obsidian",
                                                          "iron_bars",
                                                          "end_portal",
                                                          "end_gateway",
                                                          "barrier",
                                                          "command_block",
                                                          "respawn_anchor",
                                                          "structure_block",
                                                          "jigsaw",
                                                          "allow",
                                                          "deny",
                                                          "fire",
                                                          "dragon_egg"};
                const std::string name = BlockRegistry::Instance().Name(id);
                answer = id == BlockRegistry::kAir || BlockLiquid(id) ||
                         std::ranges::any_of(kImmune, [&](const char* part) {
                             return name.contains(part);
                         });
            }
            return known[id] == 1;
        }

        struct Damage {
            bool broke = false, blocked = false;
        };

        void breakBox(const Level& level, bool griefing, const Position& at, double halfWidth, double height,
                      Damage& damage) {
            const auto lowest = blockAt(at.x - halfWidth, at.y, at.z - halfWidth),
                       highest = blockAt(at.x + halfWidth, at.y + height, at.z + halfWidth);
            for (int x = lowest.x; x <= highest.x; ++x) {
                for (int z = lowest.z; z <= highest.z; ++z) {
                    for (int y = lowest.y; y <= highest.y; ++y) {
                        const uint16_t id = level.block(x, y, z);
                        if (id == BlockRegistry::kAir) {
                            continue;
                        }
                        if (immune(id)) {
                            damage.blocked |= BlockSolid(id);
                        } else if (griefing) {
                            level.setBlock(x, y, z, BlockRegistry::kAir);
                            damage.broke = true;
                        } else {
                            damage.blocked = true;
                        }
                    }
                }
            }
        }
    }

    void breakBlocksWithDragon(
        Self<Read<Dragon>, Read<Position>, Read<Rotation>, ReadWrite<Velocity>, Without<Sitting>> self,
        Shared<Level> level) {
        constexpr int kExplosionParticles = 16390;
        const auto [dragon, position, rotation, velocity] = *self;
        const auto head = dragonHead(position, rotation);
        const bool griefing = level->rule("mobgriefing");
        Damage damage;
        breakBox(*level, griefing, position, 2.5, 3.0, damage);
        breakBox(*level, griefing, {head.x, position.y + 1.0, head.z}, 1.0, 1.0, damage);
        if (damage.broke) {
            for (Session* player : level->players()) {
                player->SendLevelEvent(kExplosionParticles, position.x + head.forwardX * 3.0,
                                       position.y + 1.0, position.z + head.forwardZ * 3.0, 0);
            }
        }
        if (damage.blocked) {
            velocity = {velocity.x * 0.8, velocity.y * 0.8, velocity.z * 0.8};
        }
    }
}
