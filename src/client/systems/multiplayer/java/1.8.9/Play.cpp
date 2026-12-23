#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/java/1.8.9/Session.hpp"

#include <algorithm>
#include <mutex>

namespace perlin {
    bool java::PlayerActions::Ride189(const movement::MoveInput& input) {
        return SendRiderInput(input);
    }

    bool java::PlayerActions::Use189(const std::optional<java::session::BlockHit>& hit, bool) {
        java::session::Packet packet;
        {
            std::lock_guard lock(game.statusMutex);
            const auto& held = game.javaPlay.inventory.player[36 + std::clamp(game.inventory.selected, 0, 8)];
            packet = java::session::v189::EncodeUse(hit, held);
        }
        return game.javaSession->SendNative(packet);
    }
}
