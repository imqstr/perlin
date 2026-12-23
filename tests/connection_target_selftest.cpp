#include "client/application/ConnectionTarget.hpp"

#include <cstdio>

using namespace perlin;
using services::AccountEdition;
using Route = ConnectionTarget::Route;

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }
}

int main() {
    const auto bedrock = ConnectionTarget::server("play.example.net", false);
    check(bedrock && bedrock->route == Route::Server && bedrock->host == "play.example.net" &&
              bedrock->port == kDefaultBedrockPort,
          "a plain address is a Bedrock server on the default port");
    check(bedrock && !bedrock->javaVersion && bedrock->accountEdition() == AccountEdition::Bedrock,
          "a Bedrock server signs in with a Bedrock account");
    check(bedrock && bedrock->signaling.https && bedrock->signaling.fallbackPort == kHttpsPort,
          "a Bedrock server keeps its signaling route");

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
        check(target && target->javaVersion == server.version, "the address chooses the Java version");
        check(target && target->host == "example.net" && target->port == 25565,
              "a Java server uses the Java default port");
        check(target && target->accountEdition() == AccountEdition::Java,
              "a Java server signs in with a Java account");
    }
    check(!ConnectionTarget::server("java://host:0", false) && !ConnectionTarget::server("", false),
          "an address that cannot be parsed is no target");

    const auto local = ConnectionTarget::singleplayer();
    check(local.route == Route::Singleplayer && !local.javaVersion && !local.host.empty(),
          "singleplayer joins as Bedrock");
    const auto world = ConnectionTarget::friendWorld("Alex's world");
    check(world.route == Route::FriendWorld && world.host == "Alex's world" && world.port == 0,
          "a friend's world is named after the world");
    check(ConnectionTarget::friendWorld("").host == "friend", "an unnamed friend's world still has a name");

    std::puts(failures ? "connection target selftest FAILED" : "connection target selftest ok");
    return failures ? 1 : 0;
}
