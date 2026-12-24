#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    void GameSession::PumpInventory() {
        // Keep queued clicks until resume. The network pump can still accept an outstanding reply.
        if (!World().IsEmbeddedPaused())
            Inventory().Pump();
    }

    bool GameSession::CanStartUsingHeldItem(bool) const {
        return !Carried().Held().Empty();
    }
}
