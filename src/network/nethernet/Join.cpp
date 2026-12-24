#include "network/nethernet/Join.hpp"
#include "util/Json.hpp"

#include <mutex>
#include <random>
#include <unordered_map>

namespace perlin::nethernet {
    namespace {
        std::mutex knownMutex;
        std::unordered_map<std::string, KnownServer> knownServers;

        std::string KnownKey(const std::string& host, SignalingRoute asked) {
            return host + '|' + std::to_string(asked.port);
        }
    }

    uint64_t RandomId() {
        std::random_device random;
        uint64_t value = 0;
        while (value == 0)
            value = static_cast<uint64_t>(random()) << 32 | random();
        return value;
    }

    uint64_t NetworkId() {
        static const uint64_t id = RandomId();
        return id;
    }

    // An address with a scheme already says where to go.
    void RememberServer(const std::string& host, SignalingRoute asked, KnownServer server) {
        if (!asked.httpFallback)
            return;
        std::lock_guard lock(knownMutex);
        knownServers.insert_or_assign(KnownKey(host, asked), std::move(server));
    }

    void ForgetServer(const std::string& host, SignalingRoute asked) {
        std::lock_guard lock(knownMutex);
        knownServers.erase(KnownKey(host, asked));
    }

    std::optional<KnownServer> FindKnownServer(const std::string& host, SignalingRoute asked) {
        if (!asked.httpFallback)
            return std::nullopt;
        std::lock_guard lock(knownMutex);
        const auto known = knownServers.find(KnownKey(host, asked));
        if (known == knownServers.end())
            return std::nullopt;
        return known->second;
    }

    std::optional<NetherNetServerInfo> ParseJoinAdvertisement(std::string_view body) {
        // An empty success confirms reachability only. ApplyJoinProfile selects
        // the client version separately and preserves the missing advertisement.
        if (body.find_first_not_of(" \t\r\n") == std::string_view::npos)
            return NetherNetServerInfo{};
        return json::Read<NetherNetServerInfo>(body);
    }
}
