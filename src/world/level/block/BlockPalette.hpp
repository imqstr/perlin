#pragma once
#include "world/level/block/Blocks.hpp"

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace perlin {

    // How the connected server numbers its blocks, over the ids of BlockRegistry.
    class BlockPalette {
    public:
        explicit BlockPalette(BlockRegistry& registry) : registry(registry) {}
        static BlockPalette& Instance();
        BlockRegistry& Registry() const {
            return registry;
        }

        // Adds the blocks of a newer game version and the names the resource packs use.
        bool LoadVanillaDefinitions(const std::string& mojangBlocksJsonPath);
        bool DefinitionsLoaded() const {
            return definitionsLoaded.load(std::memory_order_acquire);
        }
        std::string ResourcePackKey(const std::string& fullName) const;

        // Call after the registry loaded.
        bool LoadVersions(const std::string& versionsJson);
        bool SequenceLoaded() const;
        void UseProtocol(int protocol);

        void SetSequential(bool on);
        bool Sequential() const {
            return sequential.load(std::memory_order_acquire);
        }
        void SetSequentialAir(int32_t runtimeId) {
            sequentialAir.store(runtimeId, std::memory_order_release);
        }
        int32_t SequentialAir() const {
            return sequentialAir.load(std::memory_order_acquire);
        }
        // Counted only while the server numbers its blocks in sequence.
        size_t SequenceCount() const;

        struct CustomRun {
            std::string name;
            std::vector<int32_t> hashes;
        };
        // Replaces the custom blocks of the last server.
        void InsertCustomRuns(std::vector<CustomRun> runs);
        bool CalibrateSequence(int32_t serverAirId);
        bool SequenceVerified() const;

        uint16_t InternRuntime(int32_t runtimeId);
        std::string RuntimeName(int32_t runtimeId) const;
        int32_t RuntimeId(uint16_t local) const;
        // The runtime ID to predict when placing a held block item. Returns 0
        // when no state can be chosen safely.
        int32_t PlacementRuntimeId(const std::string& itemName, int32_t heldRuntimeId);
        // The ladder on this side of a block, or air for the top and the bottom.
        uint16_t LadderFacing(int face) const;
        // A Java shulker box. Bedrock has no such state: it keeps the direction in the block entity.
        uint16_t ShulkerBox(const std::string& name, int face);
        int ShulkerBoxFace(uint16_t local, int told) const;

    private:
        struct VersionDelta {
            int before = 0;
            std::unordered_set<std::string> removed;
            std::map<std::string, StateList> pinned;
        };
        struct Slot {
            uint16_t id = 0;
            uint64_t key = 0;
        };

        void ChangeLayoutLocked(bool appended);
        void EnsureLayoutLocked();
        void HideOtherVersionsLocked();
        void SortOutRunsLocked();
        void BuildLayoutLocked(bool appended);

        BlockRegistry& registry;

        std::atomic<bool> definitionsLoaded{false};
        std::mutex loadMutex;
        std::unordered_map<std::string, std::string> rpKeyByName;

        std::atomic<bool> sequential{false};
        std::atomic<int32_t> sequentialAir{-1};
        mutable std::mutex mutex;
        std::vector<Slot> baseSequence, sequence;
        std::unordered_map<uint16_t, int32_t> sequenceIndex;
        std::unordered_set<uint16_t> dataDriven;
        std::unordered_set<uint16_t> versionHidden;
        std::vector<VersionDelta> versionDeltas;
        // Blocks a newer version removed, with the first protocol without them.
        // block_states.json keeps their states so older protocols still count them.
        std::unordered_map<std::string, int> retiredSince;
        int sequenceProtocol = 0;
        std::vector<CustomRun> customRuns;
        std::unordered_set<std::string> keptDataDriven;
        bool layoutVerified = false;
        bool layoutAppended = false;
        bool layoutStale = false, versionStale = false, runsStale = false;
    };

}
