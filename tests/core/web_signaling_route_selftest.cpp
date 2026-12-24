#include "network/http/WebSignalingRoute.hpp"
#include "network/http/Http.hpp"

#include <gtest/gtest.h>

using perlin::http::web::SignalingRelayUrl;

namespace {
    const std::string kPlatform = std::to_string(static_cast<int>(perlin::CurrentDeviceOs()));
    const std::string kClient = "&platform=" + kPlatform + "&id=42";
}

TEST(WebSignalingRoute, JoinGateRetriesOnce) {
    const std::string base = "http://localhost:8080/__relay-nethernet";
    EXPECT_EQ(SignalingRelayUrl(base, "mco.cubecraft.net", 19132, true, "GET", "/v1/join"),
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
                EXPECT_EQ(requests, 1);
                ++resolutions;
                return signedIn;
            }};
            const auto response = perlin::nethernet::ProbeJoin(
                [&](const std::string& path) {
                    EXPECT_EQ(resolutions, requests == 0 ? 0 : 1);
                    EXPECT_EQ(path, requests++ ? registration : std::string("/v1/join"));
                    return perlin::http::Response{requests == 1 ? status : 200, {}, {}, {}};
                },
                registration, registered, &gate);
            const bool retry = signedIn && (status == 400 || status == 403);
            EXPECT_EQ(response.status, !signedIn ? 0 : (retry ? 200 : status));
            EXPECT_EQ(requests, retry ? 2 : 1);
            EXPECT_EQ(registered, retry);
            EXPECT_EQ(gate.Ready(), signedIn);
            EXPECT_EQ(resolutions, 1);
        }
    }
    for (int status : {200, 400, 403, 404, 500}) {
        bool registered = false;
        int requests = 0;
        auto get = [&](const std::string& path) {
            EXPECT_EQ(path, requests++ ? registration : std::string("/v1/join"));
            return perlin::http::Response{requests == 1 ? status : 200, {}, {}, {}};
        };
        const auto result = perlin::nethernet::ProbeJoin(get, registration, registered);
        const bool retry = status == 400 || status == 403;
        EXPECT_EQ(result.status, retry ? 200 : status);
        EXPECT_EQ(registered, retry);
        EXPECT_EQ(requests, retry ? 2 : 1);
        requests = 0;
        EXPECT_EQ(perlin::nethernet::ProbeJoin(get, {}, registered).status, status);
        EXPECT_EQ(requests, 1);
        EXPECT_FALSE(registered);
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
        EXPECT_EQ(rejection.status, 403);
        EXPECT_FALSE(registered);
        EXPECT_EQ(requests, 2);
    }
    EXPECT_EQ(registration,
              "/v1/join?version=1.26.60&protocol=2225&platform=" + kPlatform + "&id=15699385870366490501");
    EXPECT_EQ(SignalingRelayUrl(base, "swimgg.club", 19132, true, "GET", registration),
              base + "/https/swimgg.club/19132" + registration);
    info.protocol = 944;
    info.version = "1.26.14.1";
    EXPECT_EQ(perlin::nethernet::JoinRegistrationPath(info, 42),
              "/v1/join?version=1.26.14.1&protocol=944" + kClient);
}

TEST(WebSignalingRoute, JoinProfiles) {
    const std::string base = "http://localhost:8080/__relay-nethernet";
    perlin::NetherNetServerInfo info;
    info.protocol = 944;
    info.version = "1.26.14.1";
    using namespace perlin;
    using namespace perlin::nethernet;
    JoinPreference transfer{944, "1.26.14.1", 0, {}, true, false};
    NetherNetServerInfo destination;
    destination.protocol = 121;
    destination.version = "1.0";
    EXPECT_TRUE(ApplyJoinProfile(destination, transfer));
    EXPECT_EQ(destination.protocol, 944);
    EXPECT_EQ(destination.version, std::string("1.26.14.1"));
    EXPECT_EQ(destination.advertisedProtocol, 121);
    EXPECT_EQ(destination.advertisedVersion, std::string("1.0"));
    EXPECT_EQ(JoinRegistrationPath(destination, 42), "/v1/join?version=1.26.14.1&protocol=944" + kClient);
    transfer.retryCurrent = true;
    destination.protocol = 121;
    destination.version = "1.0";
    EXPECT_TRUE(ApplyJoinProfile(destination, transfer));
    EXPECT_EQ(destination.protocol, kBedrockProtocol);
    EXPECT_EQ(destination.version, std::string(kBedrockVersion));
    const std::string currentRegistration = std::string("/v1/join?version=") + kBedrockVersion +
                                            "&protocol=" + std::to_string(kBedrockProtocol) + kClient;
    EXPECT_EQ(JoinRegistrationPath(destination, 42), currentRegistration);
    EXPECT_EQ(SignalingRelayUrl(base, "mco.cubecraft.net", 19132, true, "GET", currentRegistration),
              base + "/https/mco.cubecraft.net/19132" + currentRegistration);
    for (int protocol : {0, 121, kBedrockProtocol + 1}) {
        destination.protocol = protocol;
        destination.version = "1.0";
        EXPECT_TRUE(ApplyJoinProfile(destination, {}));
        EXPECT_EQ(destination.protocol, kBedrockProtocol);
        EXPECT_EQ(destination.advertisedProtocol, protocol);
    }
    JoinPreference retry;
    retry.retryCurrent = true;
    EXPECT_TRUE(ApplyJoinProfile(info, retry));
    EXPECT_EQ(info.protocol, kBedrockProtocol);
    EXPECT_EQ(info.advertisedProtocol, 944);
    info.protocol = 944;
    info.version = "invalid";
    EXPECT_TRUE(ApplyJoinProfile(info, {}));
    EXPECT_EQ(info.protocol, kBedrockProtocol);
    JoinPreference overrideProfile;
    overrideProfile.overrideProtocol = 944;
    overrideProfile.overrideVersion = "1.26.14.1";
    EXPECT_TRUE(ApplyJoinProfile(info, overrideProfile));
    EXPECT_EQ(info.protocol, 944);
    EXPECT_EQ(JoinRegistrationPath(info, 42), "/v1/join?version=1.26.14.1&protocol=944" + kClient);
    overrideProfile.overrideProtocol = 121;
    EXPECT_FALSE(ApplyJoinProfile(info, overrideProfile));
}

TEST(WebSignalingRoute, RejectsBadRoutes) {
    const std::string base = "http://localhost:8080/__relay-nethernet";
    perlin::NetherNetServerInfo info;
    info.protocol = 2225;
    info.version = "1.26.60";
    const auto registration = perlin::nethernet::JoinRegistrationPath(info, 15699385870366490501ULL);
    using namespace perlin;
    using namespace perlin::nethernet;
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "GET", registration + "&extra=1"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "GET",
                                "/v1/join?version=1.26&protocol=2225&platform=x&id=1"),
              std::nullopt);
    EXPECT_EQ(
        SignalingRelayUrl(base, "nethernet.playhive.com", 443, true, "POST", "/v1/join/18446744073709551615"),
        base + "/https/nethernet.playhive.com/443/v1/join/18446744073709551615");
    EXPECT_EQ(SignalingRelayUrl(base, "::1", 19132, false, "GET", "/v1/join"),
              base + "/http/::1/19132/v1/join");
    EXPECT_EQ(SignalingRelayUrl(base, "host/evil", 443, true, "GET", "/v1/join"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host%2f", 443, true, "GET", "/v1/join"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host?x", 443, true, "GET", "/v1/join"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 0, true, "GET", "/v1/join"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "POST", "/v1/join"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "GET", "/v1/join/1"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "POST", "/v1/join/1?x"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "POST", "/v1/join/123456789012345678901"),
              std::nullopt);
    EXPECT_EQ(SignalingRelayUrl(base, "host", 443, true, "PUT", "/v1/join"), std::nullopt);
    EXPECT_EQ(SignalingRelayUrl("", "host", 443, true, "GET", "/v1/join"), std::nullopt);
}
