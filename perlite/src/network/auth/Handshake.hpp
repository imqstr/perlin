#pragma once
#include <array>
#include <cstdint>
#include <expected>
#include <string>

namespace perlin::server::auth {

    // The token opens encryption at the client; the key is the server's side of the same exchange.
    struct Handshake {
        std::string token;
        std::array<uint8_t, 32> key;
    };
    std::expected<Handshake, std::string> StartHandshake(const std::string& clientKeyB64);
}
