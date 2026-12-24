#pragma once
#include "perlin/abi.hpp"
#include "perlin/host.hpp"

#include <cstdint>
#include <string>

namespace perlin::mods {}

namespace perlin::server {
    namespace abi = ::perlin::abi;
    namespace mods = ::perlin::mods;

    struct PluginCall {
        const std::string& plugin;
        const std::string& dataDir;
        uint32_t permissions = ~0u;
    };
}
