#pragma once
#include "client/systems/multiplayer/session/Views.hpp"
#include <atomic>
#include <chrono>
#include <optional>
#include <string>

namespace perlin::session {
    struct WorldState {
        std::string Name() const;
        bool HasSpawn() const;
        void GetSpawn(int out[3]) const;
        bool IsEmbeddedPaused() const;
        AdventureSettings Adventure() const;
        const WorldSettings& Settings() const;
        int DimensionId() const;
        bool DimensionChanging() const;
        float RainTarget() const;
        float ThunderTarget() const;
        bool Flat() const;
        // A new StartGame always creates a new serial, including transfers.
        uint64_t Serial() const;
        bool Hardcore() const;
        bool GetTicks(double& outTicks) const;
        bool GetTime(int64_t& outDay, int& outTicksOfDay) const;

        void NoteTime(int64_t totalOrTod);
        void NoteClock(int64_t time, bool paused);
        void SetEmbeddedPaused(bool paused);
        void SetDayCycle(bool running);
        ScreenAnimation TakeScreenAnimation();
        bool TakeCreditsRequest();
        void NoteModChunk(bool loaded, int x, int z) const;

        bool clientGen = false;
        bool flatWorld = false;
        uint64_t serial = 0;
        bool hardcore = false;

        WorldSettings settings;
        AdventureSettings adventure;
        ScreenAnimation screenAnimation;
        bool creditsRequested = false;

        std::string name;

        int spawn[3] = {0, 0, 0};
        bool haveWorldSpawn = false;

        int64_t timeTotal = -1;
        bool clockPaused = false;
        bool embeddedPaused = false;
        uint64_t overworldClockId = 0x63d7ede73c38f916ULL;
        // The chunk worker drops packets of another dimension.
        std::atomic<int> dimensionId{0};

        bool dimAckPending = false;
        std::chrono::steady_clock::time_point dimAckSince;
        bool dimSpawnAnnounced = false;
        std::optional<uint32_t> dimLoadingId;

        float rainTarget = 0.0f;
        float thunderTarget = 0.0f;
        bool dayCycleRunning = true;

        std::chrono::steady_clock::time_point timeAt;

        // A pause or a rule change commits elapsed whole ticks.
        bool ClockRunning() const;
        void CommitElapsedTicks();
    };
}
