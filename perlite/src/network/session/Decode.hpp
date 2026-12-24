#pragma once
#include "protocol/Packets.hpp"

#include <cstdint>
#include <span>

namespace perlin::server {
    template <class P> bool Decode(std::span<const uint8_t> body, P& packet) {
        net::ReadStream stream(body.data(), body.size());
        return Read(stream, packet) && stream.ok;
    }
}
