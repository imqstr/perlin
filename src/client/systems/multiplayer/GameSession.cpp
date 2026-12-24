#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    GameSession::GameSession(BlockPalette& palette) : blockPalette(palette) {}

    void GameSession::Retire() {
        Connection().Cancel();
        Disconnect();
    }

    void GameSession::InjectIncoming(uint32_t id, const std::vector<uint8_t>& body) {
        if (id != entity::kLocalActorRecord)
            HandleInjected(id, body);
        else if (Observers().replayMode)
            LocalActors().Replay(body);
    }
}
