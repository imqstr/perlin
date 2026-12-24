#include "client/application/LaunchOverrides.hpp"
#include "util/ServerAddress.hpp"

#include <gtest/gtest.h>
#include <random>
#include <string>
#include <vector>

namespace {

    struct Reference {
        std::string server, playerName;
        bool onlineLogin = false;
        bool signedOut = false;
    };

    void ReferenceApply(Reference& options, const perlin::LaunchArgs& args) {
        if (!args.server.empty())
            options.server = args.server;
        if (!args.playerName.empty())
            options.playerName = args.playerName;
        if (args.logout) {
            options.signedOut = true;
            options.onlineLogin = false;
        }
        if (args.login)
            options.onlineLogin = true;
    }

    TEST(LaunchOverrides, LaunchOverrides) {
        const std::vector<std::string> pool = {
            "",        "host",     "host:19132", "https://a.b", "https://a.b:8443/", "http://x/",
            "http://", "https://", "///",        "a//",         "[::1]:1",           "https://[::1]/"};
        std::mt19937 rng(11);
        for (int i = 0; i < 20000; ++i) {
            perlin::LaunchArgs args;
            args.server = pool[rng() % pool.size()];
            args.playerName = rng() % 3 ? "" : "Steve";
            args.login = rng() & 1;
            args.logout = rng() & 1;
            args.secure = rng() & 1;

            perlin::Options options;
            Reference ref;
            options.server = ref.server = pool[rng() % pool.size()];
            options.playerName = ref.playerName = rng() & 1 ? "Perlin" : "Alex";
            options.onlineLogin = ref.onlineLogin = rng() & 1;

            const perlin::LaunchEffects effects = perlin::ApplyLaunchOverrides(options, args);
            ReferenceApply(ref, args);
            EXPECT_EQ(options.server, ref.server);
            EXPECT_EQ(options.playerName, ref.playerName);
            EXPECT_EQ(options.onlineLogin, ref.onlineLogin);
            EXPECT_EQ(effects.signOut, ref.signedOut);
        }
    }

    TEST(LaunchOverrides, ServerTargets) {
        struct TargetCase {
            const char* text;
            bool forceHttps;
            const char* host;
            uint16_t gamePort, signalingPort, fallbackPort;
            bool https;
            bool httpFallback;
        };
        const TargetCase targets[] = {
            {"swimgg.club", false, "swimgg.club", 19132, 19132, 443, true, true},
            {" playmrg.net:19132 ", false, "playmrg.net", 19132, 19132, 443, true, true},
            {"example.org:8443", false, "example.org", 8443, 8443, 0, true, true},
            {"https://example.org/", false, "example.org", 19132, 443, 0, true, false},
            {"https://example.org:8443/", false, "example.org", 8443, 8443, 0, true, false},
            {"example.org", true, "example.org", 19132, 443, 0, true, false},
            {"http://192.168.1.2:19132", false, "192.168.1.2", 19132, 19132, 0, false, false},
            {"127.0.0.1:8000", false, "127.0.0.1", 8000, 8000, 0, false, false},
            {"[::1]:8000", false, "::1", 8000, 8000, 0, false, false},
            {"https://[::1]/", false, "::1", 19132, 443, 0, true, false},
        };
        for (const auto& test : targets) {
            const auto target = perlin::ParseServerTarget(test.text, test.forceHttps);
            EXPECT_TRUE(target.has_value());
            if (!target)
                continue;
            EXPECT_EQ(target->host, test.host);
            EXPECT_EQ(target->gamePort, test.gamePort);
            EXPECT_EQ(target->signaling.port, test.signalingPort);
            EXPECT_EQ(target->signaling.fallbackPort, test.fallbackPort);
            EXPECT_EQ(target->signaling.https, test.https);
            // Without a scheme, plain HTTP is tried after HTTPS, as the game does.
            EXPECT_EQ(target->signaling.httpFallback, test.httpFallback);
        }
        EXPECT_FALSE(perlin::ParseServerTarget("https://"));
        EXPECT_FALSE(perlin::ParseServerTarget("example.org:0"));
        EXPECT_FALSE(perlin::ParseServerTarget("example.org:19132oops"));
        EXPECT_FALSE(perlin::ParseServerTarget("[::1]:19132abc"));
        EXPECT_FALSE(perlin::ParseServerTarget("example.org:"));
        const auto maxPort = perlin::ParseServerTarget(" example.org:65535 ");
        ASSERT_TRUE(maxPort);
        EXPECT_EQ(maxPort->gamePort, 65535);
        EXPECT_FALSE(perlin::ParseServerTarget("example.org:65536"));
        const auto ipv6 = perlin::ParseServerTarget("2001:db8::1");
        ASSERT_TRUE(ipv6);
        EXPECT_EQ(ipv6->host, "2001:db8::1");
        EXPECT_EQ(ipv6->gamePort, 19132);
    }
}

TEST(LaunchOverrides, DefaultTransport) {
    EXPECT_EQ(perlin::Options{}.transport, "nethernet");
}
