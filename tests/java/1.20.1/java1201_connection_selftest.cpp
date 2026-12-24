#include "../../support/Arguments.hpp"
#include "network/java/JavaConnection.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <thread>

using namespace perlin::java;

TEST(Java1201Connection, LogsInAndAnswersKeepAlive) {
    const auto& arguments = perlin::test::arguments();
    ASSERT_GE(arguments.size(), 1) << "expects a port and an optional profile";
    const int port = std::stoi(arguments[0]);
    const std::string profile = arguments.size() > 1 ? arguments[1] : "";

    Connection connection;
    EXPECT_TRUE(connection.Open("127.0.0.1", port, "Perlin", {}, false, Version::Release1201, profile));
    bool actionBar = false;
    bool received = false;
    bool confirmed = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);

    while (!confirmed && std::chrono::steady_clock::now() < deadline) {
        connection.Poll([&](uint32_t id, Reader& in) {
            if (id == 0x46) {
                actionBar = in.String() == "{}";
                return actionBar;
            }

            if (id == 0x32) {
                confirmed = actionBar && received && in.U32() == 1 && !in.Remaining();
                return confirmed;
            }

            if (id != 0x23)
                return false;

            received = connection.Send(0x12, in.Raw(8));
            return received;
        });

        EXPECT_NE(connection.GetState(), Connection::State::Failed) << connection.Error().c_str();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    EXPECT_TRUE(confirmed) << "keepalive timeout";
    EXPECT_EQ(connection.UUID(), "00010203-0405-0607-0809-0a0b0c0d0e0f") << "binary UUID";
}
