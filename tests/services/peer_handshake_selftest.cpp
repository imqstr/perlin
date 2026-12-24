#include "network/nethernet/PeerChannel.hpp"
#include "../support/PeerLink.hpp"

#include <gtest/gtest.h>

using namespace perlin::test;

namespace {
    std::string CaseName(const testing::TestParamInfo<std::tuple<Side, int>>& info) {
        const auto [loser, index] = info.param;
        return (loser == Side::Offerer ? "Offerer" : "Answerer") + std::to_string(index);
    }
}

class PeerHandshake : public testing::TestWithParam<std::tuple<Side, int>> {};

INSTANTIATE_TEST_SUITE_P(LostDatagram, PeerHandshake,
                         testing::Combine(testing::Values(Side::Offerer, Side::Answerer),
                                          testing::Range(0, 8)),
                         CaseName);

// Loses one datagram of the handshake. Route checks always pass.
TEST_P(PeerHandshake, OpensWithinASecond) {
    rtc::SetSctpSettings(perlin::nethernet::PeerSctpSettings());
    const auto [loser, index] = GetParam();
    int sent = 0;
    bool lost = false;
    int elapsed = 0;
    {
        PeerLink link([&](Side sender, const Datagram& datagram) -> std::vector<Datagram> {
            if (!IsRouteCheck(datagram) && sender == loser && sent++ == index) {
                lost = true;
                return {};
            }
            return {datagram};
        });
        elapsed = link.Connect();
    }
    EXPECT_GE(elapsed, 0) << (lost ? "lost" : "not sent");
    EXPECT_LT(elapsed, 900);
}
