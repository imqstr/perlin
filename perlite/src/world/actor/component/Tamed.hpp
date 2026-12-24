#pragma once
#include <cstdint>
#include <string>

namespace perlin::server::actor {
    struct Tamed {
        std::string account;
        uint64_t owner = 0;
    };
}
