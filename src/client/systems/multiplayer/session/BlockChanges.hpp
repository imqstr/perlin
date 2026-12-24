#pragma once
#include "client/systems/multiplayer/session/Views.hpp"
#include <chrono>
#include <glm/vec3.hpp>
#include <optional>
#include <vector>

namespace perlin {
    class Level;
}

namespace perlin::session {
    struct BlockChanges {
        std::vector<BlockCrack> Cracks(const Level& level);
        void ClearCrack(int x, int y, int z);
        bool TakeNamesLearned();

        bool namesLearned = false;
        bool itemUseOnActive = false;
        int itemUseDest[3] = {0, 0, 0};

        struct PredictedPlace {
            int x = 0, y = 0, z = 0;
            uint16_t id = 0, previous = 0;
            // The water around the block before the prediction.
            uint16_t liquid = 0;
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

        // The blocks that went with a broken one. They come back when the server keeps that one.
        struct BrokenSupport {
            glm::ivec3 cell;
            std::vector<std::pair<glm::ivec3, uint16_t>> gone;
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
