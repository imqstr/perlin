#pragma once
#include "world/actor/Turn.hpp"

namespace perlin::server::actor {
    // The systems of a tick, in their order.
    struct ActorTick {
        std::span<const System> before;   // the dimension as a whole
        std::span<const TurnSystem> turn; // one actor after the other, each through the whole list
        std::span<const System> after;
        std::span<const TurnSystem> items; // earlier in the server's tick, one item after the other
        std::span<const System> sync;      // at the end of the server's tick: tells the players what changed
        std::span<const System> news;      // between two ticks: the part of sync that packets can cause
    };

    const ActorTick& actorTick();
}
