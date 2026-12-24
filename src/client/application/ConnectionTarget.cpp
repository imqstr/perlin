#include "client/application/ConnectionTarget.hpp"

#include "network/java/JavaTarget.hpp"

namespace perlin {
    ConnectionTarget ConnectionTarget::singleplayer() {
        return {.route = Route::Singleplayer, .host = "singleplayer", .port = 1};
    }

    ConnectionTarget ConnectionTarget::friendWorld(const std::string& name) {
        return {.route = Route::FriendWorld, .host = name.empty() ? "friend" : name};
    }

    std::optional<ConnectionTarget> ConnectionTarget::server(const std::string& address, bool forceHttps) {
        ConnectionTarget target;
        if (java::IsTarget(address)) {
            if (!java::ParseTarget(address, target.host, target.port)) {
                return std::nullopt;
            }
            target.javaVersion = java::VersionForTarget(address);
            return target;
        }
        auto parsed = ParseServerTarget(address, forceHttps);
        if (!parsed) {
            return std::nullopt;
        }
        target.host = std::move(parsed->host);
        target.port = parsed->gamePort;
        target.signaling = parsed->signaling;
        return target;
    }
}
