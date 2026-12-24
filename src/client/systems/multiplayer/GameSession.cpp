#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    GameSession::GameSession(BlockPalette& palette) : blockPalette(palette) {}

    void GameSession::Retire() {
        Connection().Cancel();
        Disconnect();
    }

    const char* GameSession::PacketName(uint32_t id) {
        return proto::PacketName(id);
    }
}
