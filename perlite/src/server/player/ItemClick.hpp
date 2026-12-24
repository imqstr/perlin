#pragma once
#include "protocol/Packets.hpp"

namespace perlin::server {
    class BlockDigging;
    class BlockPlacement;
    class BlockUse;
    class BlockWorld;
    class Buckets;
    class Equipment;
    class HeldItemUse;
    class PluginEvents;
    class RangedUse;
    class Session;

    // A click with the held item: on a block, into the air, or the one that ends the digging.
    class ItemClick {
    public:
        ItemClick(const BlockWorld& blocks, BlockUse& blockUse, BlockPlacement& placement, Buckets& buckets,
                  BlockDigging& digging, Equipment& equipment, HeldItemUse& itemUse, RangedUse& ranged,
                  PluginEvents& events);

        void Handle(Session& who, const proto::TransactionUseItem& use);

    private:
        // False when the client must be corrected.
        bool OnBlock(Session& who, const proto::TransactionUseItem& use);
        void InAir(Session& who);
        bool Reaches(const Session& who, const proto::TransactionUseItem& use) const;
        static void RaiseShield(Session& who);
        static void Correct(Session& who, const proto::TransactionUseItem& use);

        const BlockWorld& blocks;
        BlockUse& blockUse;
        BlockPlacement& placement;
        Buckets& buckets;
        BlockDigging& digging;
        Equipment& equipment;
        HeldItemUse& itemUse;
        RangedUse& ranged;
        PluginEvents& events;
    };
}
