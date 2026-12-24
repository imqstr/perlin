#pragma once
#include "server/blocks/LevelBlocks.hpp"
#include "world/container/ContainerBehaviour.hpp"
#include "world/container/ContainerKind.hpp"

#include <array>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

namespace perlin::server {
    class BlockRuleTable;
    class BlockUpdates;
    class ContainerWindows;
    class DroppedItems;
    class PlayerList;
    class Redstone;
    class WorldStorage;

    // The containers in the world's blocks.
    class Containers {
    public:
        Containers(BlockWorld& blocks, const BlockRuleTable& rules, BlockUpdates& updates,
                   const PlayerList& players, Redstone& redstone, DroppedItems& items,
                   ContainerWindows& windows);

        void Use(int kind, std::unique_ptr<ContainerBehaviour> behaviour);
        ContainerBehaviour& BehaviourOf(int kind) const {
            return *behaviours[static_cast<size_t>(kind)];
        }

        // The container of a loaded block, made when it is first asked for; null for other blocks.
        BlockContainer* At(const BlockPos& at);
        const BlockContainer* Find(const BlockPos& at) const;
        // The other half of a double chest while both halves are loaded, or null.
        BlockContainer* Partner(const BlockContainer& c);
        // The block whose window shows this container: the leading half of a double chest.
        static BlockPos WindowOf(const BlockContainer& c);
        // Its items, with those of the other half.
        std::vector<ItemStack> View(const BlockContainer& c);

        void OnBlockChanged(const BlockChange& change);
        // Everything but the machines, which run after it.
        void Tick();
        void TickMachines();
        // The items changed: circuits and viewers hear of it at the end of the machines' tick.
        void MarkChanged(const BlockContainer& c) {
            changed.insert(c.at);
        }

        // A box that was just placed takes the items it carries.
        void Unpack(const BlockPos& at, const ItemStack& box, int face);
        // Drops a shulker box with what is in it. False for every other block.
        bool DropPacked(const BlockPos& at, uint16_t block, bool evenEmpty = true);
        std::optional<int> Reading(const BlockPos& at);

        void SendActor(Session& to, const BlockPos& at) const;
        void SendActors(Session& to, ChunkPos chunk) const;

        void Save(WorldStorage& storage);
        void Load(WorldStorage& storage, int dimension, ChunkPos chunk);

        StackIds stackIds;

    private:
        struct ChunkKey {
            int dimension, x, z;
            auto operator<=>(const ChunkKey&) const = default;
        };
        static ChunkKey KeyOf(const BlockPos& at) {
            return {at.dimension, at.x >> 4, at.z >> 4};
        }
        // Whether this class writes the block actors with this id.
        bool Writes(const std::string& actorId) const;
        BlockContainer& Create(const BlockPos& at, int kind);
        void Break(const BlockPos& at);
        void PairChest(const BlockPos& at, uint16_t block);

        BlockWorld& blocks;
        const BlockRuleTable& rules;
        BlockUpdates& updates;
        const PlayerList& players;
        Redstone& redstone;
        DroppedItems& items;
        ContainerWindows& windows;
        std::array<std::unique_ptr<ContainerBehaviour>, container::KindCount> behaviours;
        std::unordered_map<BlockPos, BlockContainer, BlockPosHash> containers;
        std::set<ChunkKey> chunksWithActors;
        std::set<ChunkKey> onlyContainers; // chunks without other block actors on disk
        std::set<BlockPos> changed;
    };
}
