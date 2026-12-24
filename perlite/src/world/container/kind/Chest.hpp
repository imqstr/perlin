#pragma once
#include "server/blocks/BlockWorld.hpp"
#include "world/container/ContainerBehaviour.hpp"

namespace perlin::server {
    // A full block above keeps a chest shut.
    bool LidBlocked(const BlockWorld& blocks, const BlockPos& chest);

    class ChestBehaviour final : public StorageBehaviour {
    public:
        explicit ChestBehaviour(const BlockWorld& blocks);

        bool CanOpen(const BlockContainer& c) const override;
        const char* LidSound(bool opening) const override;
        bool WriteActor(nbt::Writer& w, const BlockContainer& c) const override;
        void Save(const BlockContainer& c, nbt::Value& out) const override;
        void Load(BlockContainer& c, const nbt::Value& in) const override;

    private:
        const BlockWorld& blocks;
    };

    class BarrelBehaviour final : public StorageBehaviour {
    public:
        BarrelBehaviour();
        const char* LidSound(bool opening) const override;
    };

    class EnderChestBehaviour final : public StorageBehaviour {
    public:
        EnderChestBehaviour();
        const char* LidSound(bool opening) const override;
    };
}
