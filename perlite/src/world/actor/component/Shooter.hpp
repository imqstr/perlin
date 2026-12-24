#pragma once
#include <cstdint>
#include <string>

namespace perlin::server::actor {
    struct Shooter {
        uint64_t id = 0;
        std::string account;
    };
}
