#pragma once
#include "client/systems/multiplayer/session/Views.hpp"
#include <chrono>
#include <optional>
#include <vector>

namespace perlin {
    class Level;
}

namespace perlin::session {
    struct BlockChanges {
        // The cracks to draw. Those of a block that changed or that nobody breaks any more go away.
        std::vector<BlockCrack> Cracks(const Level& level);
        void ClearCrack(int x, int y, int z);
        bool TakeNamesLearned();

        // The server named blocks that the palette did not know.
        bool namesLearned = false;
        bool itemUseOnActive = false;
        int itemUseDest[3] = {0, 0, 0};

        struct PredictedPlace {
            int x = 0, y = 0, z = 0;
            uint16_t id = 0, previous = 0;
            std::chrono::steady_clock::time_point at;
            uint64_t generation = 0;
        };

        struct CrackState {
            int x = 0, y = 0, z = 0;
            uint16_t targetBlock = 0;
            double progress = 0.0;
            double perSecond = 0.0;
            std::chrono::steady_clock::time_point since;
            std::optional<uint32_t> javaBreaker;
            int javaStage = 0;
        };
        std::vector<CrackState> crackStates;
        int lastClearedCrack[3] = {0, 0, 0};
        std::chrono::steady_clock::time_point lastClearedAt;

        struct BrokenSupport {
            int x, y, z;
            std::vector<std::pair<int, uint16_t>> above;
            std::chrono::steady_clock::time_point at;
        };

        // Guarded by the chunk commit lock: the chunk worker answers the player's changes.
        PendingPlace pendingPlace;
        std::vector<PredictedPlace> predictedPlaces;
        std::vector<BrokenSupport> brokenSupports;
        std::vector<int32_t> unknownBlocks;
        unsigned confirmationLogs = 0;
    };
}
