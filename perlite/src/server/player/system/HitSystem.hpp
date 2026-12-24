#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Client.hpp"
#include "server/player/component/Hits.hpp"
#include "network/session/Session.hpp"
#include "server/player/PlayerDamage.hpp"

#include <utility>

namespace perlin::server::player {
    inline void dealHits(Query<Read<Client>, ReadWrite<Hits>> players, Shared<Actions> actions) {
        for (const auto [player, client, hits] : players.each()) {
            Session& s = *client.session;
            for (const Hit& hit : std::exchange(hits.waiting, {})) {
                actions->damage.Deal(s, hit.amount, hit.cause, s.X(), s.Z());
            }
        }
    }
}
