#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/AttributesChanged.hpp"
#include "server/player/component/Client.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/Playing.hpp"
#include "network/session/Session.hpp"

namespace perlin::server::player {
    inline void showLook(Query<Read<Client>, Has<Playing, LookChanged>> players, Change<LookChanged> look) {
        for (const auto [player, client] : players.each()) {
            client.session->ShowLook();
        }
        look.clear();
    }

    inline void showAttributes(Query<Read<Client>, Has<Playing, AttributesChanged>> players,
                               Change<AttributesChanged> attributes) {
        for (const auto [player, client] : players.each()) {
            client.session->SendAttributes();
        }
        attributes.clear();
    }
}
