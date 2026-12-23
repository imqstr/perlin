#pragma once

#include <chrono>
#include <optional>

namespace perlin {
    class WorldIconCapture {
        using Clock = std::chrono::steady_clock;
        enum class Stage { Idle, WaitingForWorld, DrainingFrames, RestoreHud };

    public:
        void Start(bool& showHud) {
            Cancel(showHud);
            stage = Stage::WaitingForWorld;
        }

        void Cancel(bool& showHud) {
            if (stage == Stage::DrainingFrames || stage == Stage::RestoreHud)
                showHud = savedHud;
            readyAt.reset();
            stage = Stage::Idle;
        }

        [[nodiscard]] bool Active() const {
            return stage != Stage::Idle;
        }

        [[nodiscard]] bool Advance(Clock::time_point now, bool ready, bool obstructed, bool& showHud) {
            switch (stage) {
            case Stage::Idle:
                return false;
            case Stage::WaitingForWorld:
                if (!ready)
                    readyAt.reset();
                else if (!obstructed) {
                    if (!readyAt)
                        readyAt = now + std::chrono::seconds(4);
                    if (now >= *readyAt) {
                        savedHud = showHud;
                        showHud = false;
                        // Drain two frames built before the HUD was hidden.
                        framesToDrain = 2;
                        stage = Stage::DrainingFrames;
                    }
                }
                return false;
            case Stage::DrainingFrames:
                if (framesToDrain > 0) {
                    --framesToDrain;
                    return false;
                }
                stage = Stage::RestoreHud;
                return true;
            case Stage::RestoreHud:
                Cancel(showHud);
                return false;
            }
            return false;
        }

    private:
        Stage stage = Stage::Idle;
        bool savedHud = true;
        int framesToDrain = 0;
        std::optional<Clock::time_point> readyAt;
    };
}
