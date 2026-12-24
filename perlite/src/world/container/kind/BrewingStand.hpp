#pragma once
#include "world/container/ContainerBehaviour.hpp"

namespace perlin::server {
    // Slots: the ingredient, three bottles and the blaze powder. One powder gives twenty brews, and a
    // brew takes twenty seconds.
    class BrewingStandBehaviour final : public ContainerBehaviour {
    public:
        BrewingStandBehaviour();

        ContainerNews Tick(BlockContainer& c) override;
        std::vector<int> Outputs(const BlockContainer& c) const override;
        void IngredientChanged(BlockContainer& c) override;
        void SendProgress(Session& to, const BlockContainer& c) const override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    protected:
        std::vector<int> Inputs(const BlockContainer& c, const ItemStack& item, int face) const override;
        int Limit(int slot, int16_t item) const override;
    };
}
