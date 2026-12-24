#pragma once
#include "server/blocks/BlockWorld.hpp"
#include "world/container/ContainerBehaviour.hpp"

namespace perlin::server {
    struct WorldClock;

    // Furnaces, blast furnaces and smokers. Slots: what cooks, the fuel, the result.
    class FurnaceBehaviour final : public ContainerBehaviour {
    public:
        // `station` is the smelting station of the recipes: furnace 0, blast furnace 1, smoker 2.
        FurnaceBehaviour(const Shape& shape, int station, BlockWorld& blocks, const WorldClock& clock);

        ContainerNews Tick(BlockContainer& c) override;
        std::vector<int> Outputs(const BlockContainer& c) const override;
        void IngredientChanged(BlockContainer& c) override;
        void SendProgress(Session& to, const BlockContainer& c) const override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    protected:
        std::vector<int> Inputs(const BlockContainer& c, const ItemStack& item, int face) const override;

    private:
        bool Refuel(BlockContainer& c) const;
        void ShowFlame(const BlockPos& at, bool lit) const;

        int station;
        BlockWorld& blocks;
        const WorldClock& clock;
    };
}
