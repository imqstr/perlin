#include "server/blocks/BlockUse.hpp"

#include "network/session/Session.hpp"
#include "world/level/block/PlacementState.hpp"
#include "server/blocks/Redstone.hpp"
#include "server/level/SleepCycle.hpp"
#include "server/player/PlayerList.hpp"
#include "world/container/Containers.hpp"
#include "world/container/ContainerWindows.hpp"
#include "world/container/kind/Campfire.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <string>

namespace perlin::server {
    BlockUse::BlockUse(LevelBlocks& blocks, const BlockRuleTable& table, Redstone& redstone,
                       ContainerWindows& windows, Containers& containers, const PlayerList& players,
                       SleepCycle& sleep)
        : blocks(blocks), table(table), redstone(redstone), windows(windows), containers(containers),
          players(players), sleep(sleep) {}

    bool BlockUse::Use(Session& by, const BlockPos& at) {
        const auto block = blocks.Read(at);
        if (by.Spectator() || by.Visitor() || !by.InReach(at.x, at.y, at.z) || !block)
            return false;
        if (table[*block].container == container::Campfire) {
            BlockContainer* c = containers.At(at);
            return c && CampfireBehaviour::PutOn(*c, by);
        }
        const std::string& name = bedrock::Blocks::Get().NameOf(*block);
        if (name == "minecraft:bed" || name.ends_with("_bed")) {
            sleep.LieDown(by, at.x, at.y, at.z);
            return true;
        }
        return redstone.Use(at) || Flip(by, at, *block) || windows.Open(by, at, *block);
    }

    const char* BlockUse::OpenSound(uint16_t block, bool open) {
        const std::string& name = bedrock::Blocks::Get().NameOf(block);
        if (name.ends_with("trapdoor"))
            return open ? "TrapdoorOpen" : "TrapdoorClose";
        if (name.ends_with("fence_gate"))
            return open ? "FenceGateOpen" : "FenceGateClose";
        if (name.ends_with("_door"))
            return open ? "DoorOpen" : "DoorClose";
        return nullptr;
    }

    bool BlockUse::Flip(const Session& by, BlockPos at, uint16_t block) {
        const auto& all = bedrock::Blocks::Get();
        const std::string& name = all.NameOf(block);
        if (!OpenSound(block, true) || name == "minecraft:iron_door" || name == "minecraft:iron_trapdoor")
            return false;
        // The lower half of a door says whether it is open.
        if (all.State(block, "upper_block_bit")) {
            if (all.Flag(block, "upper_block_bit"))
                at = at.Down();
            const auto lower = blocks.Read(at), upper = blocks.Read(at.Up());
            if (!lower || !upper || !all.SameKind(*lower, block) || !all.SameKind(*upper, block) ||
                all.Flag(*lower, "upper_block_bit") || !all.Flag(*upper, "upper_block_bit"))
                return false;
            block = *lower;
        }
        const bool open = !all.Flag(block, "open_bit");
        uint16_t next = all.With(block, "open_bit", open);
        // A gate swings away from the player.
        static constexpr const char* kFaces[] = {"down", "up", "north", "south", "west", "east"};
        const int look = Looking(by.Yaw());
        const std::string* facing = all.Text(block, "minecraft:cardinal_direction");
        if (open && facing && name.ends_with("fence_gate") && *facing == kFaces[look ^ 1])
            next = all.With(next, "minecraft:cardinal_direction", std::string(kFaces[look]));
        blocks.Write(at, next);
        for (Session* s : players.In(at.dimension))
            s->PlaySound(OpenSound(block, open), at.x + 0.5, at.y + 0.5, at.z + 0.5,
                         BlockRegistry::Instance().Hash(block));
        return true;
    }
}
