#include "world/container/kind/Hopper.hpp"

#include "server/level/DroppedItems.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>

namespace perlin::server {
    namespace {
        constexpr int kCooldown = 8;
        constexpr int kUp = 1;
    }

    HopperBehaviour::HopperBehaviour(BlockWorld& blocks, Containers& containers, DroppedItems& items)
        : StorageBehaviour({.slots = 5, .window = proto::WindowType::Hopper, .actorId = "Hopper"}),
          blocks(blocks), containers(containers), items(items), transfer(containers) {}

    void HopperBehaviour::Run(BlockContainer& c, uint16_t block, bool powered) {
        const auto& all = bedrock::Blocks::Get();
        const auto facing = all.Int(block, "facing_direction");
        if (!facing || *facing < 0 || *facing > 5)
            return;
        if (all.Flag(block, "toggle_bit") != powered)
            blocks.Write(c.at, all.With(block, "toggle_bit", powered));
        if (powered || c.transferCooldown > 0)
            return;
        BlockContainer* below = containers.At(c.at.Beside(*facing));
        const bool gave = below && transfer.MoveOne(c, *below, *facing ^ 1);
        BlockContainer* above = containers.At(c.at.Up());
        const bool took = above ? transfer.MoveOne(*above, c, kUp) : Collect(c);
        if (gave || took)
            c.transferCooldown = kCooldown;
    }

    bool HopperBehaviour::Collect(BlockContainer& c) {
        const auto above = blocks.Read(c.at.Up());
        return above && !BlockSolid(*above) && items.CollectOver(c.at, [&](const ItemStack& stack) {
            return transfer.Insert(c, stack, stack.count, kUp);
        });
    }

    int HopperBehaviour::Accept(BlockContainer& c, const ItemStack& stack, int count, int face,
                                StackIds& ids) {
        const bool empty = std::ranges::all_of(c.slots, &ItemStack::Empty);
        const int taken = StorageBehaviour::Accept(c, stack, count, face, ids);
        if (taken > 0 && empty)
            c.transferCooldown = kCooldown;
        return taken;
    }

    void HopperBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        out.SetInt("TransferCooldown", c.transferCooldown);
    }

    void HopperBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        c.transferCooldown = static_cast<int>(std::clamp<int64_t>(in.Int("TransferCooldown"), 0, kCooldown));
    }
}
