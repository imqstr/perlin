#pragma once
#include "world/container/ItemTransfer.hpp"

namespace perlin::server {
    class DroppedItems;
    class PlayerList;

    // Crafts what lies in its grid when it gets power.
    class CrafterBehaviour final : public StorageBehaviour {
    public:
        CrafterBehaviour(BlockWorld& blocks, Containers& containers, DroppedItems& items,
                         const PlayerList& players);

        void Run(BlockContainer& c, uint16_t block, bool powered) override;
        int Accept(BlockContainer& c, const ItemStack& stack, int count, int face, StackIds& ids) override;
        int Reading(const BlockContainer& c) const override;
        bool WriteActor(nbt::Writer& w, const BlockContainer& c) const override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    private:
        void SetState(const BlockPos& at, const char* key, bool on);
        void Craft(BlockContainer& c, int face);

        BlockWorld& blocks;
        Containers& containers;
        DroppedItems& items;
        const PlayerList& players;
        ItemTransfer transfer;
    };
}
