#pragma once
#include <cstdint>
#include <span>

namespace perlin::server {
    class Server;
    class Session;

    // Gives a client's packet to the functions that handle it.
    void route(uint32_t id, std::span<const uint8_t> body, Session& who, Server& server);
}
