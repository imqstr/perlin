#pragma once
#include "client/services/account/AccountStore.hpp"
#include "network/java/JavaVersions.hpp"
#include "util/ServerAddress.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace perlin {
    struct ConnectionTarget {
        enum class Route : uint8_t { Server, FriendWorld, Singleplayer };

        Route route = Route::Server;
        std::string host;
        uint16_t port = 0;
        SignalingRoute signaling;
        // Bedrock when empty.
        std::optional<java::Version> javaVersion;

        services::AccountEdition accountEdition() const {
            return javaVersion ? services::AccountEdition::Java : services::AccountEdition::Bedrock;
        }

        static ConnectionTarget singleplayer();
        static ConnectionTarget friendWorld(const std::string& name);
        static std::optional<ConnectionTarget> server(const std::string& address, bool forceHttps);
    };
}
