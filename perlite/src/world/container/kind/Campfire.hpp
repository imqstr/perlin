#pragma once
#include "server/blocks/BlockWorld.hpp"
#include "world/container/ContainerBehaviour.hpp"

namespace perlin::server {
    class DroppedItems;

    // Four spots where food cooks in thirty seconds while the fire is lit.
    class CampfireBehaviour final : public ContainerBehaviour {
    public:
        CampfireBehaviour(const BlockWorld& blocks, DroppedItems& items);

        // Puts one of the held food on a free spot.
        static bool PutOn(BlockContainer& c, Session& by);
        ContainerNews Tick(BlockContainer& c) override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    private:
        const BlockWorld& blocks;
        DroppedItems& items;
    };
}
