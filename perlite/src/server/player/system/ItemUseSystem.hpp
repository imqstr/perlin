#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Client.hpp"
#include "server/player/component/Dead.hpp"
#include "server/player/component/ItemUse.hpp"
#include "server/player/component/Playing.hpp"
#include "server/player/HeldItemUse.hpp"

namespace perlin::server::player {
    inline void useItems(Query<Read<Client>, Read<ItemUse>, Has<Playing>, Without<Dead>> players,
                         Shared<Actions> actions) {
        for (const auto [player, client, use] : players.each()) {
            actions->itemUse.Tick(*client.session);
        }
    }
}
