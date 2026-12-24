#include "client/systems/multiplayer/session/WorldState.hpp"
#include "client/systems/mods/ModManager.hpp"
#include "util/SimClock.hpp"
#include "world/level/Dimension.hpp"

#include <utility>

namespace perlin::session {

    namespace {
        constexpr int kMillisecondsPerTick = 50;

        int64_t WholeTicks(SimClock::clock::duration elapsed) {
            return std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() /
                   kMillisecondsPerTick;
        }
    }

    std::string WorldState::Name() const {
        return name;
    }

    bool WorldState::HasSpawn() const {
        return haveWorldSpawn;
    }

    void WorldState::GetSpawn(int out[3]) const {
        out[0] = spawn[0];
        out[1] = spawn[1];
        out[2] = spawn[2];
    }

    bool WorldState::IsEmbeddedPaused() const {
        return embeddedPaused;
    }

    AdventureSettings WorldState::Adventure() const {
        return adventure;
    }

    const WorldSettings& WorldState::Settings() const {
        return settings;
    }

    int WorldState::DimensionId() const {
        return dimensionId;
    }

    bool WorldState::DimensionChanging() const {
        return dimAckPending;
    }

    float WorldState::RainTarget() const {
        return rainTarget;
    }

    float WorldState::ThunderTarget() const {
        return thunderTarget;
    }

    bool WorldState::Flat() const {
        return flatWorld;
    }

    uint64_t WorldState::Serial() const {
        return serial;
    }

    bool WorldState::Hardcore() const {
        return hardcore;
    }

    bool WorldState::GetTicks(double& outTicks) const {
        if (timeTotal < 0)
            return false;
        // Rendering uses the fractional tick. The day counter and pause
        // transitions only account for completed ticks.
        double advance = 0.0;
        if (ClockRunning() && timeAt.time_since_epoch().count() != 0)
            advance = std::chrono::duration<double, std::milli>(SimClock::Now() - timeAt).count() /
                      kMillisecondsPerTick;
        outTicks = static_cast<double>(timeTotal) + advance;
        return true;
    }

    bool WorldState::GetTime(int64_t& outDay, int& outTicksOfDay) const {
        if (timeTotal < 0)
            return false;
        const int64_t elapsedTicks = ClockRunning() ? WholeTicks(SimClock::Now() - timeAt) : 0;
        const int64_t total = timeTotal + elapsedTicks;
        outDay = total / kTicksPerDay;
        outTicksOfDay = static_cast<int>(total % kTicksPerDay);
        return true;
    }

    bool WorldState::ClockRunning() const {
        return dayCycleRunning && !clockPaused && !embeddedPaused;
    }

    void WorldState::CommitElapsedTicks() {
        const auto now = SimClock::Now();
        if (timeTotal >= 0 && ClockRunning() && timeAt.time_since_epoch().count() != 0)
            timeTotal += WholeTicks(now - timeAt);
        timeAt = now;
    }

    void WorldState::NoteTime(int64_t ticks) {
        timeTotal = ticks >= 0 ? ticks : ((ticks % kTicksPerDay) + kTicksPerDay) % kTicksPerDay;
        timeAt = SimClock::Now();
    }

    void WorldState::NoteClock(int64_t ticks, bool paused) {
        timeTotal = ticks;
        clockPaused = paused;
        timeAt = SimClock::Now();
    }

    void WorldState::SetEmbeddedPaused(bool paused) {
        if (embeddedPaused == paused)
            return;
        CommitElapsedTicks();
        embeddedPaused = paused;
    }

    void WorldState::SetDayCycle(bool running) {
        CommitElapsedTicks();
        dayCycleRunning = running;
    }

    ScreenAnimation WorldState::TakeScreenAnimation() {
        return std::exchange(screenAnimation, ScreenAnimation{});
    }

    bool WorldState::TakeCreditsRequest() {
        return std::exchange(creditsRequested, false);
    }

    void WorldState::NoteModChunk(bool loaded, int x, int z) const {
        auto& manager = mods::ModManager::Instance();
        const abi::Event event = loaded ? abi::Event::ChunkLoaded : abi::Event::ChunkUnloaded;
        if (!manager.Wants(event))
            return;
        abi::Writer payload;
        payload.write(abi::EventChunk{x, z, static_cast<abi::Dimension>(dimensionId.load())});
        manager.Queue(event, std::move(payload));
    }
}
