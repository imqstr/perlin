#include "../../support/Arguments.hpp"
#include "client/systems/multiplayer/java/Session.hpp"
#include "network/java/1.12.2/Java1122Wire.hpp"
#include "network/java/JavaTarget.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <thread>
using namespace perlin::java;
namespace v = perlin::java::v1122;
TEST(Java1122Connection, JoinsAndConfirmsTheTeleport) {
    ASSERT_EQ(perlin::test::arguments().size(), 1) << "expects a port";
    auto session = perlin::java::session::Create(VersionForTarget("java+340://127.0.0.1:25565"));
    EXPECT_TRUE(session->Open("127.0.0.1", static_cast<uint16_t>(std::stoi(perlin::test::arguments()[0])),
                              "Perlin", {}));
    Connection& c = *session->Transport();
    bool joined = false, alive = false, spawn = false, teleported = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline && c.GetState() != Connection::State::Failed &&
           !(joined && alive && spawn && teleported)) {
        c.Poll([&](uint32_t id, Reader& in) {
            switch (static_cast<v::Clientbound>(id)) {
            case v::Clientbound::JoinGame: {
                v::JoinGame game;
                return joined = v::ReadJoinGame(in, game) && game.entity == 42 && game.dimension == -1;
            }
            case v::Clientbound::KeepAlive: {
                auto reply = v::KeepAliveReply(in);
                return alive = reply && c.Send(static_cast<uint32_t>(reply->id), reply->body.bytes);
            }
            case v::Clientbound::SpawnPosition: {
                int x, y, z;
                in.Position(x, y, z);
                return spawn = in.ok && x == -10 && y == 64 && z == 30;
            }
            case v::Clientbound::PositionLook: {
                perlin::java::session::Correction correction;
                if (!session->ReadCorrection(in, {}, correction))
                    return false;
                return teleported = session->SendCorrection(correction);
            }
            default:
                return false;
            }
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_TRUE(joined) << c.Error();
    EXPECT_TRUE(alive);
    EXPECT_TRUE(spawn);
    EXPECT_TRUE(teleported);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
}
