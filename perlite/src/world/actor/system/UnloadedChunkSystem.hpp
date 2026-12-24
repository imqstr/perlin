#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // An actor in a chunk that is not loaded waits there.
    inline void waitForChunk(Self<Read<Position>> self, Shared<Level> level, EndTurn endTurn) {
        const auto [position] = *self;
        if (!level->loaded(position.x, position.z)) {
            endTurn();
        }
    }
}
