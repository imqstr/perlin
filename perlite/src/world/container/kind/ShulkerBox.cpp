#include "world/container/kind/ShulkerBox.hpp"

#include "world/actor/ActorManager.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>

namespace perlin::server {
    ShulkerBoxBehaviour::ShulkerBoxBehaviour(const BlockWorld& blocks)
        : StorageBehaviour(
              {.slots = 27, .slotType = proto::ContainerSlotType::Shulker, .actorId = "ShulkerBox"}),
          blocks(blocks) {}

    bool ShulkerBoxBehaviour::CanOpen(const BlockContainer& c) const {
        return !BlockSolid(blocks.Read(c.at.Beside(c.facing)).value_or(BlockRegistry::kAir));
    }

    const char* ShulkerBoxBehaviour::LidSound(bool opening) const {
        return opening ? "ShulkerBoxOpen" : "ShulkerBoxClosed";
    }

    // Boxes do not go into boxes.
    std::vector<int> ShulkerBoxBehaviour::Inputs(const BlockContainer& c, const ItemStack& item,
                                                 int face) const {
        const auto* def = BlockCatalog::Instance().ItemById(item.networkId);
        if (def && container::ShulkerName(def->name))
            return {};
        return StorageBehaviour::Inputs(c, item, face);
    }

    bool ShulkerBoxBehaviour::WriteActor(nbt::Writer& w, const BlockContainer& c) const {
        w.PutByte("facing", static_cast<int8_t>(c.facing));
        if (!c.boxItem.name.empty())
            w.PutString("CustomName", c.boxItem.name);
        return true;
    }

    void ShulkerBoxBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        out.SetByte("facing", static_cast<int8_t>(c.facing));
        out.SetByte("Findable", 0);
        if (!c.boxItem.name.empty())
            out.SetString("CustomName", c.boxItem.name);
        if (!c.boxItem.Empty())
            out.Set("PerliteBoxItem", ItemToNbt(c.boxItem, 0));
    }

    void ShulkerBoxBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        c.facing = static_cast<int>(std::clamp<int64_t>(in.Int("facing", 1), 0, 5));
        if (const auto* saved = in.Find("PerliteBoxItem"))
            ItemFromNbt(*saved, nullptr, c.boxItem);
        const uint16_t block = blocks.Read(c.at).value_or(BlockRegistry::kAir);
        if (const auto* def = BlockCatalog::Instance().ItemByName(BlockRegistry::Instance().Name(block))) {
            c.boxItem.networkId = def->networkId;
            c.boxItem.count = 1;
        }
        c.boxItem.name = in.String("CustomName", c.boxItem.name);
    }
}
