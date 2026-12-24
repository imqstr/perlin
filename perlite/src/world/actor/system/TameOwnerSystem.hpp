#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // The owner of a tame mob is an account; this finds the id it plays with at the moment.
    inline void findOwner(Self<ReadWrite<Tamed>> self, Shared<Level> level) {
        const auto [tamed] = *self;
        tamed.owner = 0;
        for (const Session* player : level->players()) {
            if (player->StorageId() == tamed.account) {
                tamed.owner = player->Id();
                return;
            }
        }
    }
}
