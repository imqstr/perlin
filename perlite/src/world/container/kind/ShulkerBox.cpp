#include "world/container/kind/ShulkerBox.hpp"

#include "server/level/ActorWorlds.hpp"
#include "server/level/DroppedItems.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>

namespace perlin::server {
    namespace {
        constexpr int kLidTicks = 10;

        // Whether a block's box is in the half of its cell that the lid of a box behind it moves into.
        bool ReachesInto(const std::array<float, 6>& box, const std::array<int, 3>& way) {
            for (size_t axis = 0; axis < 3; axis++) {
                const float low = way[axis] < 0 ? 0.5f : 0.0f, high = way[axis] > 0 ? 0.5f : 1.0f;
                if (box[axis] >= high || box[axis] + box[axis + 3] <= low)
                    return false;
            }
            return box[3] > 0 && box[4] > 0 && box[5] > 0;
        }
    }

    ShulkerBoxBehaviour::ShulkerBoxBehaviour(const BlockWorld& blocks, ActorWorlds& actors,
                                             DroppedItems& items)
        : StorageBehaviour(
              {.slots = 27, .slotType = proto::ContainerSlotType::Shulker, .actorId = "ShulkerBox"}),
          blocks(blocks), actors(actors), items(items) {}

    ContainerNews ShulkerBoxBehaviour::Tick(BlockContainer& c) {
        if (!c.lidOpen)
            c.lidTicks = std::max(0, c.lidTicks - 1);
        if (!c.lidOpen || c.lidTicks == kLidTicks)
            return ContainerNews::None;
        c.lidTicks++;
        const auto& way = kFaceOffsets[static_cast<size_t>(c.facing)];
        const std::array<int, 3> corner{c.at.x, c.at.y, c.at.z};
        constexpr double kStep = 0.5 / kLidTicks;
        const double reach = kStep * c.lidTicks;
        Push push{.dimension = c.at.dimension};
        for (size_t axis = 0; axis < 3; axis++) {
            push.low[axis] = corner[axis] + (way[axis] > 0 ? 1.0 : way[axis] < 0 ? -reach : 0.0);
            push.high[axis] = corner[axis] + (way[axis] > 0 ? 1.0 + reach : way[axis] < 0 ? 0.0 : 1.0);
            push.by[axis] = way[axis] * kStep;
        }
        actors.Shove(push);
        items.Shove(push);
        return ContainerNews::None;
    }

    bool ShulkerBoxBehaviour::CanOpen(const BlockContainer& c) const {
        const uint16_t block = blocks.Read(c.at.Beside(c.facing)).value_or(BlockRegistry::kAir);
        return !ReachesInto(bedrock::Blocks::Get().Entry(block).collision,
                            kFaceOffsets[static_cast<size_t>(c.facing)]);
    }

    const char* ShulkerBoxBehaviour::LidSound(bool opening) const {
        return opening ? "ShulkerBoxOpen" : "ShulkerBoxClosed";
    }

    // Boxes do not go into boxes.
    std::vector<int> ShulkerBoxBehaviour::Inputs(const BlockContainer& c, const ItemStack& item,
                                                 int face) const {
        if (container::ShulkerItem(item.networkId))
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
