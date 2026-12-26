#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "network/Transport.hpp"

#include <gtest/gtest.h>
#include <limits>
#include <set>
#include <string>
#include <utility>

using namespace perlin::session;

namespace {

    struct Ref {
        enum class S { Waiting, InGame, Other, Failed };
        S state = S::Other;
        bool cacheStatusSent = false;
        bool spawnSeen = false;
        std::string lastError;
        int outdated = -1;
        int cacheSends = 0;
    };

    Ref MakeRef(Ref::S state, bool sent) {
        Ref r;
        r.state = state;
        r.cacheStatusSent = sent;
        return r;
    }

    void ReferenceHandler(Ref& r, PlayStatusKind status, int code) {
        if ((status == PlayStatusKind::FailedClient || status == PlayStatusKind::FailedSpawn) &&
            r.state != Ref::S::InGame) {
            const bool clientOld = status == PlayStatusKind::FailedClient;
            r.lastError =
                clientOld ? "Perlin is outdated for this server" : "the server is outdated for Perlin";
            r.outdated = clientOld ? 1 : 2;
            r.state = Ref::S::Failed;
            return;
        }
        if (r.state == Ref::S::Waiting) {
            if (status != PlayStatusKind::LoginSuccess) {
                r.lastError = "login rejected, PlayStatus=" + std::to_string(code);
                r.state = Ref::S::Failed;
            } else if (!r.cacheStatusSent) {
                r.cacheSends++;
                r.cacheStatusSent = true;
            }
        } else if (status == PlayStatusKind::LoginSuccess && !r.cacheStatusSent) {
            r.cacheSends++;
            r.cacheStatusSent = true;
        } else if (status == PlayStatusKind::PlayerSpawn) {
            r.spawnSeen = true;
            r.state = Ref::S::InGame;
        }
    }

    void Apply(Ref& r, const PlayStatusDecision& d) {
        using A = PlayStatusDecision::Action;
        switch (d.action) {
        case A::Fail:
            r.lastError = d.error;
            if (d.outdated != OutdatedSide::None)
                r.outdated = d.outdated == OutdatedSide::Client ? 1 : 2;
            r.state = Ref::S::Failed;
            break;
        case A::SendCacheStatus:
            r.cacheSends++;
            r.cacheStatusSent = true;
            break;
        case A::EnterGame:
            r.spawnSeen = true;
            r.state = Ref::S::InGame;
            break;
        case A::Ignore:
            break;
        }
    }

    Phase PhaseOf(Ref::S s) {
        return s == Ref::S::Waiting  ? Phase::WaitingPlayStatus
               : s == Ref::S::InGame ? Phase::InGame
                                     : Phase::Other;
    }
}

TEST(SessionPolicy, AnnouncedMaxRadius) {
    EXPECT_EQ(AnnouncedMaxRadius(2), 5);
    EXPECT_EQ(AnnouncedMaxRadius(12), 12);
    EXPECT_EQ(AnnouncedMaxRadius(28), 28);
    EXPECT_EQ(AnnouncedMaxRadius(128), 28);
}

TEST(SessionPolicy, StreamingRadiusStaysInBounds) {
    for (int radius : {2, 4, 8, 16, 32, 64, 96, 128}) {
        EXPECT_EQ(RequestedStreamingRadius(radius, true, false), 2);
        EXPECT_EQ(RequestedStreamingRadius(radius, true, true), radius);
        EXPECT_EQ(RequestedStreamingRadius(radius, false, false), 2);
        EXPECT_EQ(RequestedStreamingRadius(radius, false, true), std::min(radius, 96));
    }
}

TEST(SessionPolicy, TerrainFootprint) {
    for (int x : {-3, -1, 0, 3})
        for (int z : {-3, -1, 0, 3}) {
            using Column = std::pair<int, int>;
            std::set<Column> ready{{x, z}};
            const auto hasColumn = [&](int cx, int cz) {
                return ready.contains({cx, cz});
            };
            const double blockX = x * 16.0, blockZ = z * 16.0;
            EXPECT_TRUE(TerrainFootprintReady(blockX + 8.0, blockZ + 8.0, 0.5, hasColumn));
            EXPECT_FALSE(TerrainFootprintReady(blockX, blockZ, 0.5, hasColumn));
            ready.emplace(x - 1, z);
            ready.emplace(x, z - 1);
            EXPECT_FALSE(TerrainFootprintReady(blockX, blockZ, 0.5, hasColumn));
            ready.emplace(x - 1, z - 1);
            EXPECT_TRUE(TerrainFootprintReady(blockX, blockZ, 0.5, hasColumn));
            EXPECT_FALSE(TerrainFootprintReady(blockX + 8.0, blockZ + 8.0, 16, hasColumn));
        }

    const auto anyColumn = [](int, int) {
        return true;
    };
    EXPECT_FALSE(TerrainFootprintReady(std::numeric_limits<double>::quiet_NaN(), 0, 0.5, anyColumn));
    EXPECT_FALSE(TerrainFootprintReady(0, std::numeric_limits<double>::infinity(), 16, anyColumn));
    EXPECT_FALSE(TerrainFootprintReady(1e20, 0, 0.5, anyColumn));
}

TEST(SessionPolicy, SpawnTerrain) {
    // Swim StartGame used (0.5, 0.5), while its publisher sent (46,-6).
    std::set<std::pair<int, int>> spawnColumns;
    for (int x = 45; x <= 47; ++x)
        for (int z = -7; z <= -5; ++z)
            spawnColumns.emplace(x, z);
    auto spawnReady = [&](int x, int z) {
        return spawnColumns.contains({x, z});
    };
    EXPECT_EQ(SelectSpawnTerrain(0.5, 0.5, true, true, 46, -6, 8, spawnReady), SpawnTerrain::Publisher);
    EXPECT_EQ(SelectSpawnTerrain(0.5, 0.5, true, false, 46, -6, 8, spawnReady), SpawnTerrain::Wait);
    EXPECT_EQ(SelectSpawnTerrain(741.0, -95.0, true, false, 46, -6, 8, spawnReady), SpawnTerrain::Player);
    EXPECT_EQ(SelectSpawnTerrain(700.0, -95.0, true, true, 46, -6, 8, spawnReady), SpawnTerrain::Wait);
    spawnColumns.erase({45, -7});
    EXPECT_EQ(SelectSpawnTerrain(0.5, 0.5, true, true, 46, -6, 8, spawnReady), SpawnTerrain::Wait);
    EXPECT_EQ(SelectSpawnTerrain(0.5, 0.5, false, true, 46, -6, 8, spawnReady), SpawnTerrain::Wait);

    // A remote proxy can wait for the initial ACK before it starts streaming.
    EXPECT_TRUE(CanAcknowledgeSpawnBeforeTerrain(true, true));
    EXPECT_FALSE(CanAcknowledgeSpawnBeforeTerrain(false, true));
    EXPECT_FALSE(CanAcknowledgeSpawnBeforeTerrain(true, false));
    EXPECT_EQ(SubChunkRequestAllowance(0, false), 192);
    EXPECT_EQ(SubChunkRequestAllowance(191, false), 1);
    EXPECT_EQ(SubChunkRequestAllowance(192, false), 0);
    EXPECT_EQ(SubChunkRequestAllowance(3000, true), 0);
    EXPECT_EQ(SubChunkRequestAllowance(0, true), 1536);
}

TEST(SessionPolicy, LoginProtocolSelection) {
    using ProtocolSource = LoginProtocolSelection::Source;
    const int latest = perlin::kBedrockProtocol;
    for (const int previous : {944, 2193, latest}) {
        for (const int placeholder : {0, 121, 943, latest + 1}) {
            const auto transferred = SelectLoginProtocol(latest, placeholder, previous, true);
            EXPECT_EQ(transferred.protocol, previous);
            EXPECT_EQ(transferred.source, ProtocolSource::Transfer);
            const auto fresh = SelectLoginProtocol(latest, placeholder, previous, false);
            EXPECT_EQ(fresh.protocol, latest);
            EXPECT_EQ(fresh.source, ProtocolSource::Transport);
        }
        for (const int supported : {944, 2193}) {
            const auto selected = SelectLoginProtocol(latest, supported, previous, true);
            EXPECT_EQ(selected.protocol, supported);
            EXPECT_EQ(selected.source, ProtocolSource::Advertisement);
        }
        const auto explicitLatest = SelectLoginProtocol(latest, latest, previous, true);
        EXPECT_EQ(explicitLatest.protocol, latest);
        EXPECT_EQ(explicitLatest.source, ProtocolSource::Transport);
        const auto overridden = SelectLoginProtocol(latest, 121, previous, true, 2193);
        EXPECT_EQ(overridden.protocol, 2193);
        EXPECT_EQ(overridden.source, ProtocolSource::Override);
    }
    for (const int invalidPrevious : {0, 121, 943, latest + 1}) {
        const auto selected = SelectLoginProtocol(latest, 121, invalidPrevious, true);
        EXPECT_EQ(selected.protocol, latest);
        EXPECT_EQ(selected.source, ProtocolSource::Transport);
    }

    // The real Hive log: an older entry proxy transfers to a destination
    // advertising a placeholder and rejecting the older wire protocol.
    EXPECT_EQ(SelectLoginProtocol(latest, 121, 944, true).protocol, 944);
}

TEST(SessionPolicy, RetriesWithTheAdvertisedProtocol) {
    using ProtocolSource = LoginProtocolSelection::Source;
    const int latest = perlin::kBedrockProtocol;
    perlin::NetherNetServerInfo hive;
    hive.protocol = 944;
    hive.advertisedProtocol = 121;
    const auto outdated = DecidePlayStatus(PlayStatusKind::FailedClient, 1, Phase::WaitingPlayStatus, false);
    const auto current = SelectLoginRetry(hive, 0, outdated.loginRejection, true);
    ASSERT_TRUE(current);
    EXPECT_TRUE(current->retryCurrent);
    EXPECT_FALSE(SelectLoginRetry(hive, 944, OutdatedSide::Client, true));
    EXPECT_FALSE(SelectLoginRetry(hive, 0, OutdatedSide::None, true));
    auto retried = SelectLoginProtocol(latest, 121, 944, true, 0, true);
    EXPECT_EQ(retried.protocol, latest);
    EXPECT_EQ(retried.source, ProtocolSource::CurrentRetry);
}

TEST(SessionPolicy, JoinAdvertisements) {
    const int latest = perlin::kBedrockProtocol;

    // Empty GET /v1/join, then PlayStatus 2 instead of NetworkSettings.
    // Registration and the protocol used by RequestNetworkSettings/Login must agree.
    using namespace perlin::nethernet;
    EXPECT_FALSE(ParseJoinAdvertisement("bad json"));
    const auto versioned = ParseJoinAdvertisement(R"({"protocol":2259,"version":"1.26.70"})");
    ASSERT_TRUE(versioned);
    EXPECT_EQ(versioned->protocol, 2259);
    EXPECT_EQ(versioned->version, "1.26.70");
    const auto whitespace = ParseJoinAdvertisement(" \t\r\n");
    ASSERT_TRUE(whitespace);
    EXPECT_EQ(whitespace->protocol, 0);
    EXPECT_TRUE(whitespace->version.empty());
    const auto probe = ParseJoinAdvertisement("");
    EXPECT_TRUE(probe.has_value());
    auto empty = probe.value_or(perlin::NetherNetServerInfo{});
    EXPECT_TRUE(ApplyJoinProfile(empty, {}));
    EXPECT_EQ(empty.advertisedProtocol, 0);
    EXPECT_TRUE(empty.advertisedVersion.empty());
    EXPECT_FALSE(IsInformativeAdvertisement(empty.advertisedProtocol, empty.advertisedVersion));
    EXPECT_EQ(empty.protocol, latest);
    EXPECT_EQ(empty.version, perlin::kBedrockVersion);
    EXPECT_EQ(SignalingHeaders().at("User-Agent"), "libhttpclient/1.0.0.0");
    const std::string client =
        "&platform=" + std::to_string(static_cast<int>(perlin::CurrentDeviceOs())) + "&id=42";
    EXPECT_EQ(JoinRegistrationPath(empty, 42), std::string("/v1/join?version=") + perlin::kBedrockVersion +
                                                   "&protocol=" + std::to_string(latest) + client);
    EXPECT_FALSE(SelectLoginRetry(empty, 0, OutdatedSide::Client, true));
    const auto rejected =
        DecidePlayStatus(PlayStatusKind::FailedSpawn, 2, Phase::WaitingNetworkSettings, false);
    EXPECT_EQ(rejected.outdated, OutdatedSide::Server);
    const auto fallback = SelectLoginRetry(empty, 0, rejected.loginRejection, true);
    EXPECT_TRUE(fallback.has_value());
    if (fallback) {
        perlin::NetherNetServerInfo next;
        EXPECT_TRUE(ApplyJoinProfile(next, *fallback));
        EXPECT_EQ(next.protocol, perlin::kPreviousBedrockProtocol);
        EXPECT_EQ(next.version, perlin::kPreviousBedrockVersion);
        EXPECT_EQ(next.advertisedProtocol, 0);
        EXPECT_TRUE(next.advertisedVersion.empty());
        EXPECT_EQ(JoinRegistrationPath(next, 42),
                  std::string("/v1/join?version=") + perlin::kPreviousBedrockVersion +
                      "&protocol=" + std::to_string(perlin::kPreviousBedrockProtocol) + client);
        EXPECT_FALSE(SelectLoginRetry(next, 0, rejected.loginRejection, true));
    }
    EXPECT_FALSE(SelectLoginRetry(empty, latest, rejected.loginRejection, true));
    EXPECT_FALSE(SelectLoginRetry(empty, 0, rejected.loginRejection, false));
    EXPECT_FALSE(SelectLoginRetry(empty, 0, OutdatedSide::None, true));
    for (auto phase : {Phase::WaitingPlayStatus, Phase::Other, Phase::InGame})
        EXPECT_EQ(DecidePlayStatus(PlayStatusKind::FailedSpawn, 2, phase, false).loginRejection,
                  OutdatedSide::None);
    EXPECT_EQ(
        DecidePlayStatus(PlayStatusKind::FailedSpawn, 2, Phase::WaitingNetworkSettings, true).loginRejection,
        OutdatedSide::None);
    EXPECT_EQ(DecidePlayStatus(PlayStatusKind::Other, 4, Phase::WaitingNetworkSettings, false).loginRejection,
              OutdatedSide::None);
    empty.advertisedVersion = perlin::kBedrockVersion;
    EXPECT_FALSE(SelectLoginRetry(empty, 0, rejected.loginRejection, true));
    empty.advertisedVersion.clear();
    for (int advertised : {121, 2225, latest, latest + 1}) {
        empty.advertisedProtocol = advertised;
        EXPECT_FALSE(SelectLoginRetry(empty, 0, rejected.loginRejection, true));
    }
}

TEST(SessionPolicy, InformativeAdvertisements) {
    const int latest = perlin::kBedrockProtocol;

    // Empty GET /v1/join, then PlayStatus 2 instead of NetworkSettings.
    // Registration and the protocol used by RequestNetworkSettings/Login must agree.
    using namespace perlin::nethernet;

    EXPECT_FALSE(IsInformativeAdvertisement(121, "1.0"));
    EXPECT_TRUE(IsInformativeAdvertisement(944, "1.26.14.1"));
    EXPECT_TRUE(IsInformativeAdvertisement(latest, "1.26.60"));
}

TEST(SessionPolicy, PlayStatusMatchesTheReference) {
    // Empty GET /v1/join, then PlayStatus 2 instead of NetworkSettings.
    // Registration and the protocol used by RequestNetworkSettings/Login must agree.
    using namespace perlin::nethernet;

    const PlayStatusKind kinds[] = {PlayStatusKind::LoginSuccess, PlayStatusKind::FailedClient,
                                    PlayStatusKind::FailedSpawn, PlayStatusKind::PlayerSpawn,
                                    PlayStatusKind::Other};
    const Ref::S states[] = {Ref::S::Waiting, Ref::S::InGame, Ref::S::Other, Ref::S::Failed};
    for (PlayStatusKind k : kinds)
        for (Ref::S st : states)
            for (bool sent : {false, true})
                for (int code : {0, 3, 7}) {
                    Ref a = MakeRef(st, sent), b = MakeRef(st, sent);
                    ReferenceHandler(a, k, code);
                    Apply(b, DecidePlayStatus(k, code, PhaseOf(st), sent));
                    EXPECT_EQ(a.state, b.state);
                    EXPECT_EQ(a.cacheStatusSent, b.cacheStatusSent);
                    EXPECT_EQ(a.spawnSeen, b.spawnSeen);
                    EXPECT_EQ(a.lastError, b.lastError);
                    EXPECT_EQ(a.outdated, b.outdated);
                    EXPECT_EQ(a.cacheSends, b.cacheSends);
                }
}

TEST(SessionPolicy, SpawnCycle) {
    // Empty GET /v1/join, then PlayStatus 2 instead of NetworkSettings.
    // Registration and the protocol used by RequestNetworkSettings/Login must agree.
    using namespace perlin::nethernet;

    // Initial spawn, coalesced duplicate, and a second backend/world spawn
    // over the same established transport. The pending cycle stays pending.
    EXPECT_TRUE(BeginsSpawnCycle(false, false));
    EXPECT_FALSE(BeginsSpawnCycle(true, false));
    EXPECT_TRUE(BeginsSpawnCycle(true, true));
    EXPECT_TRUE(BeginsSpawnCycle(false, true));

    // An announced spawn needs the player's own columns only, whether or not they ever come.
    EXPECT_EQ(DimensionArrivalFor(false, false).terrainPadding, 16.0);
    EXPECT_EQ(DimensionArrivalFor(false, true).terrainPadding, 0.5);
    EXPECT_EQ(DimensionArrivalFor(true, false).terrainPadding, 0.5);
    EXPECT_LT(DimensionArrivalFor(false, true).patience, DimensionArrivalFor(false, false).patience);

    EXPECT_EQ(DescribeDisconnect(0, ""), "server disconnect, reason=0");
    EXPECT_EQ(DescribeDisconnect(7, "bye"), "server disconnect, reason=7 message='bye'");
    EXPECT_TRUE(DescribeDisconnect(44, "").ends_with("--name)"));
    EXPECT_TRUE(DescribeDisconnect(44, "x").starts_with(
        "server disconnect, reason=44 message='x' (ServerIdConflict"));
    EXPECT_EQ(DescribeDisconnect(35, ""),
              DescribeDisconnect(8, "").replace(DescribeDisconnect(8, "").find("reason=8"), 8, "reason=35"));
    EXPECT_TRUE(DescribeDisconnect(8, "").ends_with(std::string("(version mismatch with Perlin's ") +
                                                    perlin::kBedrockVersion + ")"));
    EXPECT_TRUE(DescribeDisconnect(46, "").ends_with("(the server wants an Xbox login: use --login)"));
    EXPECT_EQ(DescribeDisconnect(45, "").find('('), std::string::npos);
}
