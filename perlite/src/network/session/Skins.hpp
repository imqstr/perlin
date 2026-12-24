#pragma once
#include "protocol/Packets.hpp"
#include "util/Json.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace perlin::server {
    // A UUID in the order of the protocol. One made from the seed when the text is none.
    std::array<uint8_t, 16> ParseUuid(const std::string& text, uint64_t fallbackSeed);
    // The skin that a login describes.
    proto::Skin SkinFromClientData(json::View clientData);
}
