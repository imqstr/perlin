#include "world/level/GameMode.hpp"
#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    bool GameSession::CanPlayEmotes() const {
        return Rules().emotes && Connection().InGame() && !Observers().replayMode &&
               !Connection().transferring;
    }

    int GameSession::GameType() const {
        using Mode = session::GameMode;
        const auto player = static_cast<Mode>(Player().gameType);
        if (player != Mode::InheritWorld) {
            return static_cast<int>(player);
        }
        const auto world = static_cast<Mode>(World().settings.worldGameMode);
        return static_cast<int>(session::resolveGameMode(player, world));
    }

    bool GameSession::Spectator() const {
        return session::spectatorMode(static_cast<session::GameMode>(GameType())) || Player().noClip;
    }
}
