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

TEST(ServerStatusProbe, JoinsTryHttpsFirst) {
    const auto joinRoutes = perlin::SignalingCandidates({19132, 443, true, true});
    ASSERT_EQ(joinRoutes.size(), 4) << "joins must retain their HTTPS-first fallback order";
    EXPECT_TRUE(joinRoutes[0].https);
    EXPECT_EQ(joinRoutes[0].port, 19132);
    EXPECT_TRUE(joinRoutes[1].https);
    EXPECT_EQ(joinRoutes[1].port, 443);
    EXPECT_FALSE(joinRoutes[2].https);
    EXPECT_EQ(joinRoutes[2].port, 19132);
    EXPECT_FALSE(joinRoutes[3].https);
    EXPECT_EQ(joinRoutes[3].port, 80);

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
