#pragma once
#include <mutex>
#include "world/level/Level.hpp"
#include "world/level/lighting/ChunkLighting.hpp"
#include "world/level/lighting/LightRegistry.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace perlin {
    // Sky and block light kept per chunk and changed only where the world changed.
    //
    // ChunkLighting::Compute lights a 48x48 window (the chunk and its eight neighbours) for every mesh, so each
    // chunk's light is worked out nine times over and again whenever a neighbour arrives. Here each chunk is lit
    // once when it arrives: its own sources are flooded, the light already in its neighbours flows in, light that
    // leaves it flows out (at most 15 blocks, so into the eight neighbours only), and when it goes away the light
    // that came from it is taken back out first. An edit does the same for the cells it changed. The values are
    // the same fixed point the window gives (tests/world/light_store_selftest.cpp checks them against it), so
    // meshes do not change.
    //
    // Except for ExtractMesh, callers hold level.mutex. The store lives in
    // Level::lightCache, which Clear and TakeFrom drop.
    class LightStore {
    public:
        // The store of this level, made on first use; registry gives every block's light properties.
        static LightStore& For(Level& level, const LightRegistry& registry);

        // Caller holds level.mutex. Never wait for first-use allocation.
        static LightStore* TryExisting(const Level& level);

        // Worker entry point. Owns its locks and relights copy-on-write
        // snapshots, letting level writers progress during propagation.
        // Reports chunks whose border light an edit changed to the level.
        static void ExtractMesh(Level& level, const LightRegistry& registry, const ChunkPos& pos, int yLo,
                                int yHi, ChunkLighting::Result& out);
        // Caller holds both locks. A miss never relights or changes the result.
        bool ReadCurrentHeld(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                             ChunkLighting::Result& out) const;

        // Brings the chunks around pos up to date, then copies out the 18x18 padded light of rows yLo..yHi in
        // the layout of ChunkLighting::Result.
        void Extract(const Level& level, const ChunkPos& pos, int yLo, int yHi, ChunkLighting::Result& out);
        // Extract without relighting columns that are lit but out of date (their chunk changed since):
        // the old light is used for them, and only columns never lit are lit now. For callers that can
        // show light a moment late while the chunk mesher relights those columns off the render thread.
        // Returns false when a stale column was used as it was.
        bool ExtractLitOnly(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                            ChunkLighting::Result& out);
        // The same two calls for a caller that already holds storeMutex. The render thread and the mod host take
        // it with try_lock so they never wait behind a mesh worker that is relighting columns, and the chunk
        // mesher takes it before the level lock so a worker queued for the store does not hold the level lock.
        void ExtractHeld(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                         ChunkLighting::Result& out);
        bool ExtractLitOnlyHeld(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                                ChunkLighting::Result& out);
        // Every chunk of the level up to date (tests).
        void SyncAll(const Level& level);

        size_t Bytes() const;
        size_t Chunks() const {
            return columns.size();
        }

        explicit LightStore(const LightRegistry& registry);
        // Callers may hold the level's lock shared (several mesh workers at once), so the store's own
        // state (columns, scratch) is guarded here.
        std::mutex storeMutex;
        ~LightStore();

    private:
        inline static std::mutex creation;
        static constexpr int kSections = Chunk::SECTION_COUNT;

        // Allocated apart from its count, which would push it into a larger size class.
        using Cells = std::array<uint8_t, kCells>;
        // Chunks share equal sections; Set takes its own copy first.
        using SharedSections = std::array<std::weak_ptr<Cells>, kSections>;

        struct Column {
            uint64_t version = 0;
            uint64_t borderVersion = 0;
            uint32_t dirtySections = 0;
            // A chunk next to it was lit while this one was out of date.
            bool missedUpdate = false;
            static_assert(kSections <= 32);
            std::array<std::shared_ptr<Cells>, kSections> cells;
            std::array<uint8_t, kSections> uniform{};
            // What the light was worked out from.
            std::array<std::shared_ptr<const ChunkSection>, kSections> blocks;
            uint8_t Get(int section, int cell) const {
                const auto& own = cells[static_cast<size_t>(section)];
                return own ? (*own)[static_cast<size_t>(cell)] : uniform[static_cast<size_t>(section)];
            }
            // Null where the whole section has the uniform light.
            const uint8_t* Data(int section) const {
                const auto& own = cells[static_cast<size_t>(section)];
                return own ? own->data() : nullptr;
            }
            void Set(int section, int cell, uint8_t value);
            void Compact(SharedSections& latest);
            bool SameBorder(const Column& other) const;
        };

        struct Work;
        void CheckGeneration();
        void Sync(const Level& level, const ChunkPos& pos);
        void ExtractRows(const ChunkPos& pos, int yLo, int yHi, ChunkLighting::Result& out) const;
        // Brings the light of the chunk at pos up to `now`, or takes it away when now is null.
        using ChunkMap = decltype(Level::chunks);
        void Update(const ChunkMap& chunks, const ChunkPos& pos, const Chunk* now);
        // False when a lit chunk around pos is out of date.
        bool Prepare(const ChunkMap& chunks, const ChunkPos& pos, bool selfPresent, const Chunk* self);
        bool MissedUpdateNear(const ChunkPos& pos) const;

        std::unordered_map<ChunkPos, Column, ChunkPosHash> columns;
        SharedSections latestSections;
        std::vector<uint16_t> props;
        std::vector<uint16_t> seenIds;
        const LightRegistry& registry;
        uint64_t registryGeneration = 0;
        // Edited chunks with new light on their border, kept until ExtractMesh reports them.
        std::vector<ChunkPos> borderChanges;
        std::unique_ptr<Work> work;
    };
}
