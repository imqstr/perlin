#pragma once
#include <chrono>

namespace perlin::screen {
    // One move from a world the player could see to the next one, on the same connection.
    //
    // Server networks change servers behind a proxy without reconnecting: the player is sent to an
    // empty world in another dimension and, once the client acknowledges it, back to the real one.
    // Both dimension changes belong to the same move, and the empty world is never worth showing.
    class WorldTransition {
    public:
        using TimePoint = std::chrono::steady_clock::time_point;

        // The last picture of the old world stays up this long before the loading screen replaces it.
        static constexpr std::chrono::milliseconds kHoldLimit{600};
        // A world that is still empty after this long is where the server wants the player to be.
        static constexpr std::chrono::milliseconds kEmptyWorldLimit{2000};

        void Begin(TimePoint now) {
            if (active)
                return;
            active = true;
            startedAt = now;
        }
        void End() {
            active = false;
        }
        bool Active() const {
            return active;
        }
        TimePoint StartedAt() const {
            return startedAt;
        }
        bool HoldsPicture(TimePoint now) const {
            return active && now - startedAt < kHoldLimit;
        }
        bool MayShow(bool worldHasBlocks, TimePoint now) const {
            return !active || worldHasBlocks || now - startedAt >= kEmptyWorldLimit;
        }

    private:
        bool active = false;
        TimePoint startedAt{};
    };
}
