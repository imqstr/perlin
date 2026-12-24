#include "network/nethernet/WebOfferCompatibility.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using perlin::nethernet::CompatibleWebOffer;
TEST(WebOfferCompatibility, RemovesUnsupportedLines) {
    const std::string original =
        "v=0\r\na=extmap-allow-mixed\r\na=msid-semantic: WMS\r\n"
        "a=group:BUNDLE 0\r\nm=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\na=mid:0\r\n"
        "a=ice-ufrag:abc\r\na=ice-pwd:secret\r\na=ice-options:trickle renomination\r\n"
        "a=fingerprint:sha-256 AA:BB\r\na=setup:actpass\r\na=sctp-port:5000\r\na=max-message-size:262144\r\n"
        "a=candidate:1 1 udp 123 abc.local 9999 typ host generation 0 network-id 1 network-cost 10\r\n"
        "a=candidate:2 1 UDP 123 192.0.2.1 9999 typ srflx raddr 192.0.2.2 rport 88 generation 0\r\n"
        "a=candidate:3 1 tcp 123 abc.local 9 typ host tcptype active generation 0\r\na=end-of-candidates\r\n";
    const auto output = CompatibleWebOffer(original);
    for (const char* removed :
         {"extmap-allow-mixed", "msid-semantic", "renomination", "network-id", "network-cost", "generation"})
        EXPECT_THAT(output, testing::Not(testing::HasSubstr(removed)));
    for (const char* retained :
         {"a=group:BUNDLE 0", "a=ice-ufrag:abc", "a=ice-pwd:secret", "a=fingerprint:sha-256 AA:BB",
          "a=setup:actpass", "a=sctp-port:5000", "a=max-message-size:262144", "typ host",
          "typ srflx raddr 192.0.2.2 rport 88", "tcptype active", "a=end-of-candidates"})
        EXPECT_THAT(output, testing::HasSubstr(retained));
    EXPECT_EQ(CompatibleWebOffer(output), output);
    EXPECT_EQ(CompatibleWebOffer(original + "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n"),
              original + "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n");
}
