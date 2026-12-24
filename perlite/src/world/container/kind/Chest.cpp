#include "world/container/kind/Chest.hpp"

#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <cstdlib>

namespace perlin::server {
    bool LidBlocked(const BlockWorld& blocks, const BlockPos& chest) {
        const auto& above =
            bedrock::Blocks::Get().Entry(blocks.Read(chest.Up()).value_or(BlockRegistry::kAir));
        return above.collisionCube && above.solid && !above.transparent;
    }

    ChestBehaviour::ChestBehaviour(const BlockWorld& blocks)
        : StorageBehaviour({.slots = 27, .actorId = "Chest"}), blocks(blocks) {}

    bool ChestBehaviour::CanOpen(const BlockContainer& c) const {
        return !LidBlocked(blocks, c.at);
    }

    const char* ChestBehaviour::LidSound(bool opening) const {
        return opening ? "ChestOpen" : "ChestClosed";
    }

    bool ChestBehaviour::WriteActor(nbt::Writer& w, const BlockContainer& c) const {
        if (c.partner) {
            w.PutByte("pairlead", c.leads ? 1 : 0);
            w.PutInt("pairx", c.partner->x);
            w.PutInt("pairz", c.partner->z);
        }
        return true;
    }

    void ChestBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        out.SetByte("Findable", 0);
        if (c.partner) {
            out.SetByte("pairlead", c.leads ? 1 : 0);
            out.SetInt("pairx", c.partner->x);
            out.SetInt("pairz", c.partner->z);
        }
    }

    void ChestBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        if (!in.Find("pairx") || !in.Find("pairz"))
            return;
        const int64_t x = in.Int("pairx"), z = in.Int("pairz");
        if (std::abs(x - c.at.x) + std::abs(z - c.at.z) != 1)
            return;
        c.partner = BlockPos{c.at.dimension, static_cast<int>(x), c.at.y, static_cast<int>(z)};
        c.leads = in.Int("pairlead") != 0;
    }

    BarrelBehaviour::BarrelBehaviour()
        : StorageBehaviour({.slots = 27, .slotType = proto::ContainerSlotType::Barrel, .actorId = "Barrel"}) {
    }

    const char* BarrelBehaviour::LidSound(bool opening) const {
        return opening ? "BarrelOpen" : "BarrelClose";
    }

    EnderChestBehaviour::EnderChestBehaviour() : StorageBehaviour({.slots = 27}) {}

    const char* EnderChestBehaviour::LidSound(bool opening) const {
        return opening ? "EnderChestOpen" : "EnderChestClosed";
    }
}
