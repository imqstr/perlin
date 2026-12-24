#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    GameSession::GameSession(BlockPalette& palette, const session::VersionRules& rules)
        : blockPalette(palette), rules(rules) {}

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

    void GameSession::AdoptWorld(GameSession& source) {
        NetLevel().TakeFrom(source.NetLevel());
        BlockEntities().TakeFrom(source.BlockEntities());
    }

    void GameSession::ReplayEpoch(int64_t epoch) {
        NetLevel().SetEpoch(epoch);
    }

    bool GameSession::ReplayRewindWorld(int64_t epoch) {
        return NetLevel().RewindTo(epoch);
    }
}
