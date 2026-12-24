#pragma once

#include "client/systems/multiplayer/java/shared/InventoryActions.hpp"
#include "client/systems/multiplayer/java/shared/PlayerActions.hpp"
#include "client/systems/multiplayer/java/shared/Screens.hpp"
#include "client/systems/multiplayer/java/shared/WorldActions.hpp"
#include "client/systems/multiplayer/java/shared/packets/PlayPackets.hpp"

#include <optional>
#include <string>

namespace perlin::java {
    // The steps that one version of the game does in its own way.
    struct VersionActions {
        bool (PlayPackets::*decode)(uint32_t id, Reader& in);
        bool (PlayPackets::*send)(uint32_t id, const Writer& packet);
        bool (PlayerActions::*ride)(const movement::MoveInput& input);
        bool (PlayerActions::*use)(const std::optional<session::BlockHit>& hit, bool offhand);
        bool (PlayerActions::*useInAir)(bool offhand, std::optional<PositionLook> view);
        void (WorldActions::*predictPlace)(int x, int y, int z, uint16_t state);
        bool (InventoryActions::*sendClick)(const InventoryActions::ClickRequest& click);
        bool (Screens::*canFetchPack)(const std::string& url, const std::string& hash);
        void (Screens::*downloadPack)(const std::string& url, const std::string& hash);
    };

    const VersionActions& ActionsFor(Version version);
}
