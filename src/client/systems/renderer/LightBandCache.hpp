#pragma once
#include "world/level/Level.hpp"
#include "world/level/lighting/ChunkLighting.hpp"
#include "world/level/lighting/LightRegistry.hpp"

#include <atomic>
#include <memory>
#include <chrono>
#include <deque>
#include <cstdint>
#include <limits>
#include <unordered_map>

namespace perlin {
    class ThreadPool;
    class LightBandCache {
    public:
        using TimePoint = std::chrono::steady_clock::time_point;

        explicit LightBandCache(const LightRegistry& registry) : registry(registry) {}

        uint8_t At(Level& level, int bx, int by, int bz, TimePoint now, ThreadPool* workers = nullptr);

        // When a mesh worker is active, prefer cached lighting even for
        // first use. Keep the previous band (sky on first use) while waiting
        // and retain a bounded fallback for chunks that never get meshed.
        void SetDeferRelight(bool defer) {
            deferRelight = defer;
        }
        // An exported video frame has no deadline: light every band it shows from the current world
        // instead of spreading the work over frames.
        void SetUnlimited(bool on) {
            unlimited = on;
        }

    private:
        int FrameBudget() const {
            return unlimited ? std::numeric_limits<int>::max() : 2;
        }
        // A worker owns only a detached neighborhood and this result. It
        // cannot access a destroyed renderer or an unloaded world.
        struct Refresh {
            uint64_t key, area;
            int cx, cz;
            ChunkLighting::Result lit;
            // Stored with release after lit is written; load it with acquire before reading lit.
            std::atomic<bool> ready{false};
            // Set when the worker task is destroyed, whether it ran or the pool discarded it. The
            // worker stores ready first, so finished without ready means no result will arrive.
            std::atomic<bool> finished{false};
        };
        std::shared_ptr<Refresh> pending;
        struct Band {
            ChunkLighting::Result lit;
            TimePoint at;
            uint64_t counter = 0;
            uint64_t area = 0;
            TimePoint retryAfter{};
            TimePoint staleSince{}; // first refresh that used out-of-date columns as they were
        };
        static constexpr std::chrono::milliseconds kMaxDeferred{1000};

        const LightRegistry& registry;
        std::unordered_map<uint64_t, Band> bands;
        std::deque<uint64_t> insertionOrder;
        const Level* owner = nullptr;
        TimePoint budgetFrame{};
        int budget = 0;
        uint64_t lightGeneration = 0;
        uint64_t levelGeneration = 0;
        bool deferRelight = false;
        bool unlimited = false;
    };
}
