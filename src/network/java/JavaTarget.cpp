#include "network/java/JavaTarget.hpp"

namespace perlin::java {
    TargetProtocol ProtocolForTarget(std::string_view address) {
        address = str::TrimView(address);
        if (address.starts_with(kScheme1201))
            return TargetProtocol::Java1201;

        if (address.starts_with(kScheme1122))
            return TargetProtocol::Java1122;
        if (address.starts_with(kScheme))
            return TargetProtocol::Java189;
        return TargetProtocol::Bedrock;
    }

    bool IsTarget(std::string_view address) {
        return ProtocolForTarget(address) != TargetProtocol::Bedrock;
    }

    Version VersionForTarget(std::string_view address) {
        const auto protocol = ProtocolForTarget(address);
        if (protocol == TargetProtocol::Java1201)
            return Version::Release1201;

        return protocol == TargetProtocol::Java1122 ? Version::Release1122 : Version::Release189;
    }

    std::string_view Scheme(TargetProtocol protocol) {
        switch (protocol) {
        case TargetProtocol::Java189:
            return kScheme;
        case TargetProtocol::Java1201:
            return kScheme1201;
        case TargetProtocol::Java1122:
            return kScheme1122;
        default:
            return {};
        }
    }

    std::string Address(std::string_view address) {
        address = str::TrimView(address);
        address.remove_prefix(Scheme(ProtocolForTarget(address)).size());
        return std::string(address);
    }

    std::string Target(std::string_view address, TargetProtocol protocol) {
        return std::string(Scheme(protocol)) + Address(address);
    }

    std::string Target(std::string_view address, bool java) {
        return Target(address, java ? TargetProtocol::Java189 : TargetProtocol::Bedrock);
    }

    bool ParseTarget(std::string_view address, std::string& host, uint16_t& port) {
        address = str::TrimView(address);
        address.remove_prefix(Scheme(ProtocolForTarget(address)).size());
        if (address.empty() || address.find_first_of("/?#@ \t\r\n") != std::string_view::npos)
            return false;
        if (!ParseServerAddress(address, host, port))
            return false;
        constexpr uint16_t defaultJavaPort = 25565;
        constexpr size_t maxHostBytes = 255;
        if (!HasExplicitPort(address))
            port = defaultJavaPort;
        else {
            const auto text = address.substr(address.rfind(':') + 1);
            if (text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos)
                return false;
        }
        return !host.empty() && host.size() <= maxHostBytes;
    }

    bool Loopback(std::string_view host) {
        return host == "127.0.0.1" || host == "::1" || host == "localhost";
    }
}
