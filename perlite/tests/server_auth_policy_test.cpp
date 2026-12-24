#include "test_auth.hpp"
#include "test_util.hpp"

#include "network/auth/LoginVerifier.hpp"
#include "network/loopback/LoopbackListener.hpp"
#include "server/Config.hpp"

using namespace perlin::server;

int main() {
    EventQueue queue;
    LoopbackListener listener;
    std::string error;
    CHECK(listener.Start(queue, error));
    const auto endpoint = listener.Connect();
    std::vector<NetEvent> events;
    queue.Drain(events);
    if (!endpoint || events.size() != 1 || !events[0].connection) {
        std::fprintf(stderr, "failed to open loopback connection\n");
        return 1;
    }
    const bool local = events[0].connection->Local();
    CHECK(local);

    ServerConfig config;
    for (bool online : {false, true}) {
        for (bool embedded : {false, true}) {
            config.xboxAuth = online;
            config.loopbackOnly = embedded;
            CHECK(config.RequiresXboxAuth(local) == (online && !embedded));
            CHECK(config.RequiresXboxAuth(false) == online);
        }
    }

    testauth::Account player("Solo", "2535400000000001");
    const auto& roots = auth::DefaultRootKeys();
    const auto offline =
        auth::VerifyLogin(player.Identity(player.Chain(false), 2), player.ClientToken(), roots);
    CHECK(offline.chainValid && offline.clientDataValid && !offline.xboxVerified);

    testauth::Key service;
    const auto now = testauth::Now();
    const std::string header = testauth::B64Url(R"({"alg":"ES384","kid":"unavailable-service-key"})");
    const std::string payload = testauth::B64Url(
        "{\"cpk\":\"" + player.player.spki + "\",\"xid\":\"" + player.xuid +
        "\",\"xname\":\"Solo\","
        "\"aud\":\"api://auth-minecraft-services/multiplayer\",\"iss\":\"https://issuer.example\",\"nbf\":" +
        std::to_string(now - 60) + ",\"exp\":" + std::to_string(now + 3600) + "}");
    const std::string input = header + "." + payload;
    const std::string token = input + "." + testauth::B64Url(service.Sign(input));
    const std::string identity = "{\"AuthenticationType\":0,\"Token\":\"" + token + "\"}";
    const auto unverified = auth::VerifyLogin(identity, player.ClientToken(), roots);
    CHECK(unverified.chainValid && unverified.clientDataValid && !unverified.xboxVerified);
    CHECK(unverified.name == "Solo" && unverified.xuid.empty());

    testauth::Account wrongKey("Wrong", "");
    const auto invalid = auth::VerifyLogin(identity, wrongKey.ClientToken(), roots);
    CHECK(!invalid.chainValid && !invalid.xboxVerified);
    CHECK(!auth::VerifyLogin(player.Identity(player.Chain(false), 2), wrongKey.ClientToken(), roots)
               .chainValid);

    listener.Stop();
    if (g_failed)
        return 1;
    std::puts("server_auth_policy_test ok");
    return 0;
}
