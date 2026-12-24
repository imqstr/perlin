#include "client/features/servers/ServerStatusProbe.hpp"

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <future>
#include <optional>
#include <vector>

namespace {
    using namespace std::chrono_literals;
    using perlin::SignalingRoute;
    using perlin::servers::ProbeServerStatus;

    void CheckEarlyResponse(bool slowHttps) {
        std::promise<void> blocked;
        std::promise<void> release;
        std::promise<bool> published;
        auto started = blocked.get_future();
        auto unblocked = release.get_future();
        auto response = published.get_future();
        std::atomic<int> publications{0};
        auto query = std::async(std::launch::async, [&] {
            return ProbeServerStatus(
                {19132, 443, true, true},
                [&](SignalingRoute candidate) -> std::optional<bool> {
                    if (candidate.https == slowHttps) {
                        blocked.set_value();
                        unblocked.wait();
                    } else if (started.wait_for(3s) != std::future_status::ready) {
                        return std::nullopt;
                    }
                    return candidate.https;
                },
                [&](bool https, auto) {
                    if (++publications == 1)
                        published.set_value(https);
                },
                [] {
                    return false;
                });
        });
        const bool arrived = response.wait_for(4s) == std::future_status::ready;
        release.set_value();
        EXPECT_TRUE(query.get()) << "the server should answer";
        EXPECT_TRUE(arrived) << "the faster scheme must publish while the other is stalled";
        EXPECT_NE(response.get(), slowHttps);
        EXPECT_EQ(publications, 1) << "a late response must not replace the first result";
    }
}

TEST(ServerStatusProbe, FasterSchemeAnswersFirst) {
    CheckEarlyResponse(true);
    CheckEarlyResponse(false);
}

TEST(ServerStatusProbe, AddressesInTheOrderOfTheGame) {
    using Routes = std::vector<std::pair<bool, uint16_t>>;
    const auto routes = [](uint16_t port) {
        Routes result;
        for (const auto& candidate : perlin::SignalingCandidates(perlin::AnyScheme(port)))
            result.emplace_back(candidate.https, candidate.port);
        return result;
    };
    EXPECT_EQ(routes(19132), (Routes{{true, 19132}, {false, 19132}, {true, 443}}));
    EXPECT_EQ(routes(8000), (Routes{{true, 8000}, {false, 8000}, {true, 443}}));
    EXPECT_EQ(routes(443), (Routes{{true, 443}, {false, 443}}));
}

TEST(ServerStatusProbe, AsksOneAddressAtATime) {
    int asked = 0;
    EXPECT_TRUE(ProbeServerStatus(
        perlin::AnyScheme(19132),
        [&](SignalingRoute) -> std::optional<int> {
            ++asked;
            return 1;
        },
        [](int, auto) {},
        [] {
            return false;
        }));
    EXPECT_EQ(asked, 1);
}

TEST(ServerStatusProbe, StaysOnHttps) {
    std::vector<uint16_t> attempted;
    const bool answered = ProbeServerStatus(
        {19132, 443, true, false},
        [&](SignalingRoute candidate) -> std::optional<int> {
            EXPECT_TRUE(candidate.https) << "HTTPS-only addresses must stay on HTTPS";
            attempted.push_back(candidate.port);
            return std::nullopt;
        },
        [](int, auto) {
            ADD_FAILURE() << "exhausted candidates must not publish a success";
        },
        [] {
            return false;
        });
    EXPECT_FALSE(answered) << "HTTPS-only status must exhaust the original ports in order";
    EXPECT_EQ(attempted, (std::vector<uint16_t>{19132, 443}));
}
