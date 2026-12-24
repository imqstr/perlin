#include "client/services/control/ClientControl.hpp"
#include "client/systems/input/InputManager.hpp"
#include "util/Json.hpp"
#include <gtest/gtest.h>
#include <httplib.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include <chrono>
#include <thread>

using namespace perlin;

TEST(ClientControl, ControlledActionsReachTheInput) {
    Input input;
    Options options;
    InputManager manager(input, options);
    std::bitset<kActionCount> held;
    held.set(static_cast<size_t>(Action::Forward));
    held.set(static_cast<size_t>(Action::Jump));
    manager.SetControlTick(10);
    manager.SetControlActions(held, 12);
    manager.Poll();
    EXPECT_TRUE(manager.Pressed(Action::Jump));
    EXPECT_EQ(manager.Axis(Action::Forward, Action::Back), 1);
    manager.SetControlTick(11);
    EXPECT_TRUE(manager.IsDown(Action::Jump));
    manager.SetControlTick(12);
    EXPECT_FALSE(manager.IsDown(Action::Jump));
    manager.SetControlActions(held, 14);
    manager.Poll();
    EXPECT_TRUE(manager.Pressed(Action::Jump));
    manager.SetServerLocks(512);
    EXPECT_FALSE(manager.IsDown(Action::Forward));
    EXPECT_EQ(manager.Axis(Action::Forward, Action::Back), 0);
    EXPECT_EQ(manager.AxisBeforeServerLocks(Action::Forward, Action::Back), 1);
    manager.SetServerLocks(4);
    EXPECT_EQ(manager.Axis(Action::Forward, Action::Back), 0);
    EXPECT_EQ(manager.AxisBeforeServerLocks(Action::Forward, Action::Back), 1);
    manager.SetModFreeze(true);
    EXPECT_EQ(manager.AxisBeforeServerLocks(Action::Forward, Action::Back), 0);
    manager.SetModFreeze(false);
    manager.SetServerLocks(0);
    manager.SetBlocked(true);
    manager.SetControlActions({}, 14);
    manager.SetControlActions(held, 14);
    manager.Poll();
    EXPECT_FALSE(manager.Pressed(Action::Jump));
    EXPECT_FALSE(manager.IsDown(Action::Jump));
    EXPECT_EQ(manager.AxisBeforeServerLocks(Action::Forward, Action::Back), 0);
    manager.SetBlocked(false);
}

TEST(ClientControl, ServesCommandsAndState) {
    httplib::Server probe;
    const int port = probe.bind_to_any_port("127.0.0.1");
    EXPECT_GE(port, 1024);
    probe.stop();
    ClientControl server;
    EXPECT_TRUE(server.Start(port));
    httplib::Client client("127.0.0.1", port);
    client.set_connection_timeout(2);
    client.set_read_timeout(2);
    const std::string token = server.Token();
    EXPECT_EQ(token.size(), 32);
    auto result = client.Get("/state");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 401);
    result = client.Post("/command", {{"X-Perlin-Token", std::string(token.size(), '0')}},
                         R"({"op":"shutdown"})", "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 401);
    result = client.Get("/state?token=" + token);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 401);
    result = client.Get("/?token=" + token);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 200);
    EXPECT_TRUE(result->body.contains(token));
    EXPECT_FALSE(result->body.contains("__PERLIN_TOKEN__"));
    EXPECT_TRUE(server.TakeCommands().empty());
    client.set_default_headers({{"X-Perlin-Token", token}});
    result = client.Post("/command", R"({"op":"input","actions":["forward","jump"],"ticks":20})",
                         "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 202);
    auto commands = server.TakeCommands();
    ASSERT_EQ(commands.size(), 1);
    EXPECT_EQ(commands[0].id, 1);
    EXPECT_EQ(commands[0].ticks, 20);
    result = client.Post("/command", R"({"op":"input","actions":["unknown"]})", "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 400);
    result = client.Post("/command", R"({"op":"input","ticks":-1})", "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 400);
    result = client.Post("/command", R"({"op":"shutdown"})", "text/plain");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 415);
    result = client.Post("/command", {{"Origin", "https://unrelated.example"}}, R"({"op":"shutdown"})",
                         "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 403);
    EXPECT_TRUE(server.TakeCommands().empty());
    result = client.Post("/command", R"({"op":"character","key":128578})", "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 202);
    commands = server.TakeCommands();
    ASSERT_EQ(commands.size(), 1);
    EXPECT_EQ(commands[0].key, 128578);
    result = client.Post("/command", R"({"op":"character","key":55296})", "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 400);
    result = client.Post("/command", R"({"op":"key","key":128578})", "application/json");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 400);
    ControlSnapshot snapshot;
    snapshot.tick = 41;
    snapshot.corrections = 3;
    snapshot.position = {1, 2, 3};
    ControlActor actor;
    actor.runtimeId = "9007199254740993";
    actor.uniqueId = "-9223372036854775807";
    actor.vehicleUid = "9007199254740995";
    actor.type = "minecraft:boat";
    actor.position = {4, 5, 6};
    snapshot.actors.push_back(actor);
    server.Publish(snapshot);
    result = client.Get("/state");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 200);
    auto state = result ? json::Read<ControlSnapshot>(result->body) : std::nullopt;
    ASSERT_TRUE(state);
    EXPECT_EQ(state->tick, 41);
    EXPECT_EQ(state->corrections, 3);
    EXPECT_EQ(state->position[2], 3);
    ASSERT_TRUE(state);
    ASSERT_EQ(state->actors.size(), 1);
    EXPECT_EQ(state->actors[0].runtimeId, actor.runtimeId);
    EXPECT_EQ(state->actors[0].uniqueId, actor.uniqueId);
    EXPECT_EQ(state->actors[0].vehicleUid, actor.vehicleUid);
    EXPECT_EQ(state->actors[0].position[2], 6);
    ASSERT_TRUE(result);
    EXPECT_TRUE(result->body.contains("\"9007199254740993\""));
    const uint8_t bgra[16] = {0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255};
    server.Frame(2, 2, 8, bgra, false);
    for (int i = 0; i < 200; ++i) {
        result = client.Get("/frame");
        if (!result || result->status != 202)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, 200);
    int w = 0, h = 0, n = 0;
    auto* pixels = result ? stbi_load_from_memory(reinterpret_cast<const unsigned char*>(result->body.data()),
                                                  static_cast<int>(result->body.size()), &w, &h, &n, 3)
                          : nullptr;
    ASSERT_TRUE(pixels);
    EXPECT_EQ(w, 2);
    EXPECT_EQ(h, 2);
    EXPECT_GT(pixels[0], 200);
    EXPECT_LT(pixels[1], 50);
    EXPECT_LT(pixels[2], 50);
    stbi_image_free(pixels);
    EXPECT_TRUE(server.TakeFrameRequest());
    EXPECT_FALSE(server.TakeFrameRequest());
    server.Trace("{\"tick\":41}");
    result = client.Get("/trace");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->body, "{\"tick\":41}\n");
    server.Stop();
}
