#include "server/Server.hpp"

namespace perlin::server {
    std::unique_ptr<Listener> CreateNetherNetListener(const ServerConfig&, ServerStatus) {
        return nullptr;
    }
}
