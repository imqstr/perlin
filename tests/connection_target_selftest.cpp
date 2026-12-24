#include "client/application/ConnectionTarget.hpp"

#include <gtest/gtest.h>

using namespace perlin;
using services::AccountEdition;
using Route = ConnectionTarget::Route;

TEST(ConnectionTarget, BedrockServers) {
    const auto bedrock = ConnectionTarget::server("play.example.net", false);
    ASSERT_TRUE(bedrock) << "a plain address is a Bedrock server on the default port";
    EXPECT_EQ(bedrock->route, Route::Server);
    EXPECT_EQ(bedrock->host, "play.example.net");
    EXPECT_EQ(bedrock->port, kDefaultBedrockPort);
    ASSERT_TRUE(bedrock) << "a Bedrock server signs in with a Bedrock account";
    EXPECT_FALSE(bedrock->javaVersion);
    EXPECT_EQ(bedrock->accountEdition(), AccountEdition::Bedrock);
    ASSERT_TRUE(bedrock) << "a Bedrock server keeps its signaling route";
    EXPECT_TRUE(bedrock->signaling.https);
    EXPECT_EQ(bedrock->signaling.fallbackPort, kHttpsPort);
}

TEST(ConnectionTarget, JavaServers) {
    const struct {
        const char* address;
        java::Version version;
    } javaServers[]{
        {"java://example.net", java::Version::Release189},
        {"java+340://example.net", java::Version::Release1122},
        {"java-1.20.1://example.net", java::Version::Release1201},
    };
    for (const auto& server : javaServers) {
        const auto target = ConnectionTarget::server(server.address, false);
        ASSERT_TRUE(target) << "the address chooses the Java version";
        EXPECT_EQ(target->javaVersion, server.version);
        ASSERT_TRUE(target) << "a Java server uses the Java default port";
        EXPECT_EQ(target->host, "example.net");
        EXPECT_EQ(target->port, 25565);
        ASSERT_TRUE(target) << "a Java server signs in with a Java account";
        EXPECT_EQ(target->accountEdition(), AccountEdition::Java);
    }
}

TEST(ConnectionTarget, RejectsBadAddresses) {
    EXPECT_FALSE(ConnectionTarget::server("java://host:0", false))
        << "an address that cannot be parsed is no target";
    EXPECT_FALSE(ConnectionTarget::server("", false));
}

TEST(ConnectionTarget, Singleplayer) {
    const auto local = ConnectionTarget::singleplayer();
    EXPECT_EQ(local.route, Route::Singleplayer) << "singleplayer joins as Bedrock";
    EXPECT_FALSE(local.javaVersion);
    EXPECT_FALSE(local.host.empty());
}

TEST(ConnectionTarget, FriendWorlds) {
    const auto world = ConnectionTarget::friendWorld("Alex's world");
    EXPECT_EQ(world.route, Route::FriendWorld) << "a friend's world is named after the world";
    EXPECT_EQ(world.host, "Alex's world");
    EXPECT_EQ(world.port, 0);
    EXPECT_EQ(ConnectionTarget::friendWorld("").host, "friend")
        << "an unnamed friend's world still has a name";
}
