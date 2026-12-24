#include "world/container/kind/Crafter.hpp"

#include "network/session/Session.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/player/PlayerList.hpp"
#include "world/crafting/Crafter.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>

namespace perlin::server {
    namespace {
        constexpr int kDelay = 4, kAnimation = 8;

        bool Disabled(const BlockContainer& c, size_t slot) {
            return (c.crafterDisabled & (1u << slot)) != 0;
        }

        // The face it throws to, from an orientation such as "north_up".
        int FrontOf(uint16_t block) {
            static constexpr std::string_view kNames[] = {"down_",  "up_",   "north_",
                                                          "south_", "west_", "east_"};
            const std::string* orientation = bedrock::Blocks::Get().Text(block, "orientation");
            for (int face = 0; orientation && face < 6; ++face)
                if (orientation->starts_with(kNames[face]))
                    return face;
            return -1;
        }
    }

    CrafterBehaviour::CrafterBehaviour(BlockWorld& blocks, Containers& containers, DroppedItems& items,
                                       const PlayerList& players)
        : StorageBehaviour({.slots = 9,
                            .window = proto::WindowType::Crafter,
                            .slotType = proto::ContainerSlotType::Crafter,
                            .actorId = "Crafter"}),
          blocks(blocks), containers(containers), items(items), players(players), transfer(containers) {}

    void CrafterBehaviour::SetState(const BlockPos& at, const char* key, bool on) {
        if (const auto block = blocks.Read(at))
            blocks.Write(at, bedrock::Blocks::Get().With(*block, key, on));
    }

    void CrafterBehaviour::Run(BlockContainer& c, uint16_t block, bool powered) {
        const int face = FrontOf(block);
        if (face < 0)
            return;
        if (c.crafterAnimation > 0 && --c.crafterAnimation == 0)
            SetState(c.at, "crafting", false);
        const bool due = c.triggerDelay > 0 && --c.triggerDelay == 0;
        if (bedrock::Blocks::Get().Flag(block, "triggered_bit") != powered) {
            SetState(c.at, "triggered_bit", powered);
            if (powered && c.triggerDelay == 0)
                c.triggerDelay = kDelay;
        }
        if (due && blocks.Read(c.at.Beside(face)))
            Craft(c, face);
    }

    void CrafterBehaviour::Craft(BlockContainer& c, int face) {
        const auto match = MatchCrafter(c.slots);
        const auto play = [&](const char* sound) {
            for (Session* s : players.In(c.at.dimension))
                s->PlaySound(sound, c.at.x + .5, c.at.y + .5, c.at.z + .5);
        };
        if (!match)
            return play("CrafterFail");
        const CraftRecipe& recipe = *match->recipe;
        ItemStack result{.networkId = recipe.outputId, .meta = static_cast<uint16_t>(recipe.outputData)};
        for (const ItemStack& stack : c.slots)
            if (recipe.dyesBox && container::ShulkerItem(stack.networkId))
                result = stack.As(recipe.outputId);
        for (int i = 0; i < 9; ++i)
            if (match->consume[i])
                transfer.Take(c, i, match->consume[i]);
        BlockContainer* to = containers.At(c.at.Beside(face));
        const auto& way = kFaceOffsets[static_cast<size_t>(face)];
        const auto emit = [&](ItemStack out, int count) {
            out.count = static_cast<uint16_t>(count);
            if (to)
                out.count = static_cast<uint16_t>(count - transfer.Insert(*to, out, count, face ^ 1));
            items.Spawn(out, {c.at.dimension, c.at.x + .5 + way[0] * .7, c.at.y + .5 + way[1] * .7,
                              c.at.z + .5 + way[2] * .7, way[0] * .2, way[1] * .2 + .1, way[2] * .2});
        };
        emit(result, recipe.outputCount);
        for (const auto& rest : recipe.byproducts)
            emit({.networkId = rest.itemId, .meta = static_cast<uint16_t>(rest.metadata)}, rest.count);
        c.crafterAnimation = kAnimation;
        SetState(c.at, "crafting", true);
        play("CrafterCraft");
    }

    // Every item goes to the enabled slot that holds the least.
    int CrafterBehaviour::Accept(BlockContainer& c, const ItemStack& stack, int count, int, StackIds& ids) {
        int taken = 0;
        for (; !stack.Empty() && taken < count; ++taken) {
            ItemStack* least = nullptr;
            for (size_t i = 0; i < c.slots.size(); ++i) {
                ItemStack& slot = c.slots[i];
                const bool fits =
                    slot.Empty() || (slot.Same(stack) && slot.count < MaxStack(stack.networkId));
                if (fits && !Disabled(c, i) && (!least || slot.count < least->count))
                    least = &slot;
            }
            if (!least)
                break;
            const int had = least->Empty() ? 0 : least->count;
            *least = stack;
            least->count = static_cast<uint16_t>(had + 1);
            least->stackId = ids.Next();
        }
        return taken;
    }

    int CrafterBehaviour::Reading(const BlockContainer& c) const {
        int used = 0;
        for (size_t i = 0; i < c.slots.size(); ++i)
            used += !c.slots[i].Empty() || Disabled(c, i);
        return used;
    }

    bool CrafterBehaviour::WriteActor(nbt::Writer& w, const BlockContainer& c) const {
        w.PutShort("disabled_slots", static_cast<int16_t>(c.crafterDisabled));
        return true;
    }

    void CrafterBehaviour::Save(const BlockContainer& c, nbt::Value& out) const {
        out.SetShort("disabled_slots", static_cast<int16_t>(c.crafterDisabled));
    }

    void CrafterBehaviour::Load(BlockContainer& c, const nbt::Value& in) const {
        c.crafterDisabled = static_cast<uint16_t>(in.Int("disabled_slots")) & 0x1ff;
        for (size_t i = 0; i < c.slots.size(); ++i)
            if (!c.slots[i].Empty())
                c.crafterDisabled &= static_cast<uint16_t>(~(1u << i));
        const uint16_t block = blocks.Read(c.at).value_or(BlockRegistry::kAir);
        c.crafterAnimation = bedrock::Blocks::Get().Flag(block, "crafting") ? 1 : 0;
    }
}
