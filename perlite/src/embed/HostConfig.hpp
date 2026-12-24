#pragma once
#include "server/Config.hpp"

#include <expected>
#include <string>

namespace perlin::server {
    // The settings in dir, with those that the host program gives as JSON on top.
    std::expected<ServerConfig, std::string> HostConfig(const std::string& dir, const std::string& overrides,
                                                        bool loopbackOnly);
}
