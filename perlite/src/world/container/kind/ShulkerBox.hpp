#pragma once
#include "server/blocks/BlockWorld.hpp"
#include "world/container/ContainerBehaviour.hpp"

namespace perlin::server {
    class ShulkerBoxBehaviour final : public StorageBehaviour {
    public:
        explicit ShulkerBoxBehaviour(const BlockWorld& blocks);

        bool CanOpen(const BlockContainer& c) const override;
        const char* LidSound(bool opening) const override;
        bool WriteActor(nbt::Writer& w, const BlockContainer& c) const override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    protected:
        std::vector<int> Inputs(const BlockContainer& c, const ItemStack& item, int face) const override;

    private:
        const BlockWorld& blocks;
    };
}
