#include "client/systems/multiplayer/session/WorldState.hpp"
#include "util/SimClock.hpp"
#include "world/level/Dimension.hpp"

namespace perlin::session {

    namespace {
        constexpr int kMillisecondsPerTick = 50;

        int64_t WholeTicks(SimClock::clock::duration elapsed) {
            return std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() /
                   kMillisecondsPerTick;
        }
    }

    std::string WorldState::Name() const {
        std::lock_guard lock(settingsMutex);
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
        return embeddedPaused.load();
    }

    AdventureSettings WorldState::Adventure() const {
        std::lock_guard<std::mutex> lk(settingsMutex);
        return adventure;
    }

    WorldSettings WorldState::Settings() const {
        std::lock_guard<std::mutex> lk(settingsMutex);
        return settings;
    }

    int WorldState::DimensionId() const {
        return dimensionId;
    }

    bool WorldState::DimensionChanging() const {
        return dimAckPending.load();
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
        return serial.load(std::memory_order_acquire);
    }

    bool WorldState::Hardcore() const {
        return hardcore;
    }

    bool WorldState::GetTicks(double& outTicks) const {
        std::lock_guard lock(timeMutex);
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
        std::lock_guard lock(timeMutex);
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
}
