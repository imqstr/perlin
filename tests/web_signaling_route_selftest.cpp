#include "network/http/WebSignalingRoute.hpp"
#include "network/http/Http.hpp"
#include <cstdlib>
#include <iostream>

using perlin::http::web::SignalingRelayUrl;

int main() {
    const std::string base = "http://localhost:8080/__relay-nethernet";
    int checks = 0;
    const auto expect = [&](auto actual, auto expected) {
        ++checks;
        if (actual != expected) {
            std::cerr << "unexpected signaling route/profile at check " << checks << "\n";
            std::exit(1);
        }
    };
    expect(SignalingRelayUrl(base, "mco.cubecraft.net", 19132, true, "GET", "/v1/join"),
           base + "/https/mco.cubecraft.net/19132/v1/join");
    perlin::NetherNetServerInfo info;
    info.protocol = 2225;
    info.version = "1.26.60";
    const auto registration = perlin::nethernet::JoinRegistrationPath(info, 15699385870366490501ULL);
    for (bool signedIn : {false, true}) {
        for (int status : {200, 400, 403, 500}) {
            bool registered = true;
            int requests = 0;
            int resolutions = 0;
            perlin::nethernet::JoinGate gate{[&] {
                expect(requests, 1);
                ++resolutions;
                return signedIn;
            }};
            const auto response = perlin::nethernet::ProbeJoin(
                [&](const std::string& path) {
                    expect(resolutions, requests == 0 ? 0 : 1);
                    expect(path, requests++ ? registration : std::string("/v1/join"));
                    return perlin::http::Response{requests == 1 ? status : 200, {}, {}, {}};
                },
                registration, registered, &gate);
            const bool retry = signedIn && (status == 400 || status == 403);
            expect(response.status, !signedIn ? 0 : (retry ? 200 : status));
            expect(requests, retry ? 2 : 1);
            expect(registered, retry);
            expect(gate.Ready(), signedIn);
            expect(resolutions, 1);
        }
    }
    for (int status : {200, 400, 403, 404, 500}) {
        bool registered = false;
        int requests = 0;
        auto get = [&](const std::string& path) {
            expect(path, requests++ ? registration : std::string("/v1/join"));
            return perlin::http::Response{requests == 1 ? status : 200, {}, {}, {}};
        };
        const auto result = perlin::nethernet::ProbeJoin(get, registration, registered);
        const bool retry = status == 400 || status == 403;
        expect(result.status, retry ? 200 : status);
        expect(registered, retry);
        expect(requests, retry ? 2 : 1);
        requests = 0;
        expect(perlin::nethernet::ProbeJoin(get, {}, registered).status, status);
        expect(requests, 1);
        expect(registered, false);
    }
    {
        bool registered = true;
        int requests = 0;
        const auto rejection = perlin::nethernet::ProbeJoin(
            [&](const std::string&) {
                ++requests;
                return perlin::http::Response{403, "Forbidden", {}, {}};
            },
            registration, registered);
        expect(rejection.status, 403);
        expect(registered, false);
        expect(requests, 2);
    }
    expect(registration,
           std::string("/v1/join?version=1.26.60&protocol=2225&platform=1&id=15699385870366490501"));
    expect(SignalingRelayUrl(base, "swimgg.club", 19132, true, "GET", registration),
           base + "/https/swimgg.club/19132" + registration);
    info.protocol = 944;
    info.version = "1.26.14.1";
    expect(perlin::nethernet::JoinRegistrationPath(info, 42),
           std::string("/v1/join?version=1.26.14.1&protocol=944&platform=1&id=42"));
    using namespace perlin;
    using namespace perlin::nethernet;
    JoinPreference transfer{944, "1.26.14.1", 0, {}, true, false};
    NetherNetServerInfo destination;
    destination.protocol = 121;
    destination.version = "1.0";
    expect(ApplyJoinProfile(destination, transfer), true);
    expect(destination.protocol, 944);
    expect(destination.version, std::string("1.26.14.1"));
    expect(destination.advertisedProtocol, 121);
    expect(destination.advertisedVersion, std::string("1.0"));
    expect(JoinRegistrationPath(destination, 42),
           std::string("/v1/join?version=1.26.14.1&protocol=944&platform=1&id=42"));
    transfer.retryCurrent = true;
    destination.protocol = 121;
    destination.version = "1.0";
    expect(ApplyJoinProfile(destination, transfer), true);
    expect(destination.protocol, kBedrockProtocol);
    expect(destination.version, std::string(kBedrockVersion));
    const std::string currentRegistration = std::string("/v1/join?version=") + kBedrockVersion +
                                            "&protocol=" + std::to_string(kBedrockProtocol) +
                                            "&platform=1&id=42";
    expect(JoinRegistrationPath(destination, 42), currentRegistration);
    expect(SignalingRelayUrl(base, "mco.cubecraft.net", 19132, true, "GET", currentRegistration),
           base + "/https/mco.cubecraft.net/19132" + currentRegistration);
    for (int protocol : {0, 121, kBedrockProtocol + 1}) {
        destination.protocol = protocol;
        destination.version = "1.0";
        expect(ApplyJoinProfile(destination, {}), true);
        expect(destination.protocol, kBedrockProtocol);
        expect(destination.advertisedProtocol, protocol);
    }
    JoinPreference retry;
    retry.retryCurrent = true;
    expect(ApplyJoinProfile(info, retry), true);
    expect(info.protocol, kBedrockProtocol);
    expect(info.advertisedProtocol, 944);
    info.protocol = 944;
    info.version = "invalid";
    expect(ApplyJoinProfile(info, {}), true);
    expect(info.protocol, kBedrockProtocol);
    JoinPreference overrideProfile;
    overrideProfile.overrideProtocol = 944;
    overrideProfile.overrideVersion = "1.26.14.1";
    expect(ApplyJoinProfile(info, overrideProfile), true);
    expect(info.protocol, 944);
    expect(JoinRegistrationPath(info, 42),
           std::string("/v1/join?version=1.26.14.1&protocol=944&platform=1&id=42"));
    overrideProfile.overrideProtocol = 121;
    expect(ApplyJoinProfile(info, overrideProfile), false);
    expect(SignalingRelayUrl(base, "host", 443, true, "GET", registration + "&extra=1"), std::nullopt);
    expect(SignalingRelayUrl(base, "host", 443, true, "GET",
                             "/v1/join?version=1.26&protocol=2225&platform=2&id=1"),
           std::nullopt);
    expect(
        SignalingRelayUrl(base, "nethernet.playhive.com", 443, true, "POST", "/v1/join/18446744073709551615"),
        base + "/https/nethernet.playhive.com/443/v1/join/18446744073709551615");
    expect(SignalingRelayUrl(base, "::1", 19132, false, "GET", "/v1/join"), base + "/http/::1/19132/v1/join");
    expect(SignalingRelayUrl(base, "host/evil", 443, true, "GET", "/v1/join"), std::nullopt);
    expect(SignalingRelayUrl(base, "host%2f", 443, true, "GET", "/v1/join"), std::nullopt);
    expect(SignalingRelayUrl(base, "host?x", 443, true, "GET", "/v1/join"), std::nullopt);
    expect(SignalingRelayUrl(base, "host", 0, true, "GET", "/v1/join"), std::nullopt);
    expect(SignalingRelayUrl(base, "host", 443, true, "POST", "/v1/join"), std::nullopt);
    expect(SignalingRelayUrl(base, "host", 443, true, "GET", "/v1/join/1"), std::nullopt);
    expect(SignalingRelayUrl(base, "host", 443, true, "POST", "/v1/join/1?x"), std::nullopt);
    expect(SignalingRelayUrl(base, "host", 443, true, "POST", "/v1/join/123456789012345678901"),
           std::nullopt);
    expect(SignalingRelayUrl(base, "host", 443, true, "PUT", "/v1/join"), std::nullopt);
    expect(SignalingRelayUrl("", "host", 443, true, "GET", "/v1/join"), std::nullopt);
    std::cout << checks << " signaling route and profile checks passed\n";
}
