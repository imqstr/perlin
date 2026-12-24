#include "client/systems/multiplayer/session/BlockChanges.hpp"
#include "world/level/Level.hpp"

#include <algorithm>
#include <utility>

namespace perlin::session {
    bool BlockChanges::TakeNamesLearned() {
        return std::exchange(namesLearned, false);
    }

    void BlockChanges::ClearCrack(int x, int y, int z) {
        std::erase_if(crackStates, [&](const CrackState& c) {
            return c.x == x && c.y == y && c.z == z;
        });
        lastClearedCrack[0] = x;
        lastClearedCrack[1] = y;
        lastClearedCrack[2] = z;
        lastClearedAt = std::chrono::steady_clock::now();
    }

    std::vector<BlockCrack> BlockChanges::Cracks(const Level& level) {
        constexpr double kJavaTimeoutSeconds = 20.0;
        constexpr double kBedrockTimeoutSeconds = 15.0;
        constexpr double kExpiredProgress = 1.25;
        constexpr int kCrackStages = 10;
        const auto now = std::chrono::steady_clock::now();
        std::vector<BlockCrack> out;
        for (auto it = crackStates.begin(); it != crackStates.end();) {
            const double ageSeconds = std::chrono::duration<double>(now - it->since).count();
            if (ageSeconds > (it->javaBreaker ? kJavaTimeoutSeconds : kBedrockTimeoutSeconds)) {
                it = crackStates.erase(it);
                continue;
            }
            if (it->javaBreaker) {
                out.push_back({it->x, it->y, it->z, it->javaStage});
                ++it;
                continue;
            }
            bool loaded = false;
            const auto current = level.GetBlock(it->x, it->y, it->z, loaded);
            if (!loaded || current != it->targetBlock) {
                it = crackStates.erase(it);
                continue;
            }
            const double raw = it->progress + it->perSecond * ageSeconds;
            if (raw > kExpiredProgress) {
                it = crackStates.erase(it);
                continue;
            }
            const double progress = std::clamp(raw, 0.0, 1.0);
            out.push_back(
                {it->x, it->y, it->z, std::min(kCrackStages - 1, static_cast<int>(progress * kCrackStages))});
            ++it;
        }
        return out;
    }
}
