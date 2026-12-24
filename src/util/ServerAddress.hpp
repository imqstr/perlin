#pragma once
#include "util/Strings.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin {
    inline constexpr uint16_t kDefaultBedrockPort = 19132;
    inline constexpr uint16_t kHttpsPort = 443;

    // Call after parsing succeeds. Bare IPv6 colons belong to the host.
    inline bool HasExplicitPort(std::string_view address) {
        if (address.starts_with('['))
            return !address.ends_with(']');
        const auto colon = address.find(':');
        return colon != std::string_view::npos && colon == address.rfind(':');
    }

    inline bool ParseServerAddress(std::string_view raw, std::string& host, uint16_t& port) {
        const std::string_view text = str::TrimView(raw);
        host = text;
        port = kDefaultBedrockPort;
        std::string_view portText;
        if (text.starts_with('[')) {
            const size_t close = text.find(']');
            if (close == std::string_view::npos)
                return false;
            host = text.substr(1, close - 1);
            if (close + 1 == text.size())
                return !host.empty();
            if (text[close + 1] != ':')
                return false;
            portText = text.substr(close + 2);
        } else {
            const size_t colon = text.rfind(':');

            if (colon == std::string_view::npos || text.find(':') != colon)
                return !host.empty();
            host = text.substr(0, colon);
            portText = text.substr(colon + 1);
        }
        portText = str::TrimView(portText);
        int value = 0;
        const auto [end, ec] = std::from_chars(portText.data(), portText.data() + portText.size(), value);
        if (ec != std::errc() || end != portText.data() + portText.size() || value <= 0 ||
            value > std::numeric_limits<uint16_t>::max())
            return false;
        port = static_cast<uint16_t>(value);
        return !host.empty();
    }

    struct SignalingRoute {
        uint16_t port = 0;
        uint16_t fallbackPort = 0;
        bool https = true;
        // No scheme was given: like the game, fall back to plain HTTP when
        // HTTPS cannot reach the signaling server.
        bool httpFallback = false;
    };

    // The game's order: both schemes on the port, then HTTPS on its own port.
    inline std::vector<SignalingRoute> SignalingCandidates(SignalingRoute route) {
        std::vector<SignalingRoute> candidates{{route.port, 0, route.https, false}};
        if (route.httpFallback && route.https)
            candidates.push_back({route.port, 0, false, false});
        if (route.fallbackPort)
            candidates.push_back({route.fallbackPort, 0, route.https, false});
        return candidates;
    }

    // For an address without a scheme.
    inline SignalingRoute AnyScheme(uint16_t port) {
        return {port, port == kHttpsPort ? uint16_t{0} : kHttpsPort, true, true};
    }

    inline std::string SignalingUrl(std::string_view host, const SignalingRoute& route) {
        std::string url = route.https ? "https://" : "http://";
        if (host.contains(':'))
            url.append("[").append(host).append("]");
        else
            url += host;
        return url + ":" + std::to_string(route.port);
    }

    struct ServerTarget {
        std::string host;
        uint16_t gamePort = 0;
        SignalingRoute signaling;
    };

    inline std::optional<ServerTarget> ParseServerTarget(std::string_view address, bool forceHttps = false) {
        address = str::TrimView(address);
        constexpr std::string_view httpsPrefix = "https://";
        constexpr std::string_view httpPrefix = "http://";
        const bool explicitHttps = address.starts_with(httpsPrefix);
        const bool explicitHttp = address.starts_with(httpPrefix);
        if (explicitHttps || explicitHttp)
            address.remove_prefix(explicitHttps ? httpsPrefix.size() : httpPrefix.size());
        while (address.ends_with('/'))
            address.remove_suffix(1);

        ServerTarget target;
        if (!ParseServerAddress(address, target.host, target.gamePort))
            return std::nullopt;
        const bool loopback =
            target.host == "localhost" || target.host == "127.0.0.1" || target.host == "::1";
        const bool https = forceHttps || explicitHttps || (!explicitHttp && !loopback);
        const bool explicitPort = HasExplicitPort(address);
        if (https && !explicitHttps && !forceHttps) {
            target.signaling = AnyScheme(target.gamePort);
            return target;
        }
        target.signaling = {target.gamePort, 0, https, false};
        if (https && !explicitPort) {
            target.signaling.port = kHttpsPort;
        } else if (https && target.gamePort == kDefaultBedrockPort) {
            target.signaling.fallbackPort = kHttpsPort;
        }
        return target;
    }
}
