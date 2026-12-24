#include "network/nethernet/LanSession.hpp"
#include "network/nethernet/LanWire.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <charconv>
#include <string>
#include <string_view>

namespace {
    std::vector<uint8_t> Hex(std::string_view text) {
        std::vector<uint8_t> out;
        for (size_t i = 0; i + 1 < text.size(); i += 2) {
            unsigned byte = 0;
            const auto result = std::from_chars(text.data() + i, text.data() + i + 2, byte, 16);
            if (result.ec != std::errc{} || result.ptr != text.data() + i + 2)
                return {};
            out.push_back(static_cast<uint8_t>(byte));
        }
        return out;
    }
}

TEST(LanSignaling, ReliableResponse) {
    using namespace perlin::lan;
    using namespace perlin::lan::wire;

    const auto response = Hex("53015f5003161a479e92558f4cb2045c2c33c1f197351d375bfc51442d2937cc1"
                              "ac0da384bc372354b4ad00fb22fb5edb22934721a836e11680d1c950601d8c84fbd"
                              "4a525c2b7f2f449c26d9116b84a87057b3c75c681ce186fb28ef19b67333cdf137"
                              "2e3cac8fd866332ebf5aa44be01f3cd199fdd06489c84e4344f2f0efaae0ee4043"
                              "aabcb1f87f4484d01a356191");
    Packet decoded;
    EXPECT_TRUE(Decode(response, decoded)) << "decode the Bedrock reliable response envelope";
    EXPECT_EQ(decoded.kind, ReliableMessage) << "recover the enclosed signal and its delivery identifiers";
    EXPECT_EQ(decoded.sender, 17);
    EXPECT_EQ(decoded.recipient, 42);
    EXPECT_EQ(decoded.version, 1);
    EXPECT_EQ(decoded.stream, 99);
    EXPECT_EQ(decoded.sequence, 9);
    EXPECT_EQ(decoded.text, "CONNECTRESPONSE 77 v=0\r\n");
    EXPECT_EQ(Encode(decoded), response) << "encode the Bedrock reliable response envelope";

    const auto ack = Hex("4b7138625e537c4a0ab45812dd78e2d6fed713009a20de7b1e61d88f0df516fd9"
                         "9c8b607c61cc1b3c12a5601004d321d574d5a0863ceff3691254e11ffb4b1f10b"
                         "14d2820c23e68a72b70cd0326e3000");
    EXPECT_EQ(Encode({.kind = Ack, .sender = 42, .version = 1, .recipient = 17, .stream = 99, .sequence = 9}),
              ack)
        << "acknowledge a reliable signal with reversed addresses and its original stream and sequence";
}

TEST(LanSignaling, RejectsAnotherRecipient) {
    using namespace perlin::lan;
    using namespace perlin::lan::wire;
    Packet decoded;

    const auto wrongRecipient = Hex("5914bb99d56375be9b1d65f4bd1ab6854df678007b714a81fe78e5cb3d872b571"
                                    "ac0da384bc372354b4ad00fb22fb5eda4a83d7c5390ffcafce9a1143f0122b24fbd"
                                    "4a525c2b7f2f449c26d9116b84a87057b3c75c681ce186fb28ef19b67333cdf137"
                                    "2e3cac8fd866332ebf5aa44be01f3cd199fdd06489c84e4344f2f0efaae0ee4043"
                                    "aabcb1f87f4484d01a356191");
    EXPECT_FALSE(Decode(wrongRecipient, decoded))
        << "reject a wrapped message addressed to another recipient";
}

TEST(LanSignaling, LongOffersKeepTheirText) {
    using namespace perlin::lan;
    using namespace perlin::lan::wire;
    Packet decoded;

    const std::string longSdp = "CONNECTREQUEST 9 " + std::string(2000, 'a');
    EXPECT_TRUE(Decode(Encode({.kind = Message, .sender = 17, .recipient = 42, .text = longSdp}), decoded))
        << "retain the full SDP when the legacy length field is capped";
    EXPECT_EQ(decoded.kind, Message);
    EXPECT_EQ(decoded.text, longSdp);
    const auto reliableOffer = Encode({.kind = ReliableMessage,
                                       .sender = 17,
                                       .version = 1,
                                       .recipient = 42,
                                       .stream = 99,
                                       .sequence = 10,
                                       .text = longSdp});
    const auto offerMac = Hex("e77dcced7b81ff705e1354fa01001ace631bebfff1901a0a4d8d6bc757dd8ed8");
    EXPECT_TRUE(Decode(reliableOffer, decoded))
        << "cap the inner signal length while authenticating the entire reliable offer";
    EXPECT_EQ(decoded.text, longSdp);
    EXPECT_TRUE(std::equal(offerMac.begin(), offerMac.end(), reliableOffer.begin()));
}

TEST(LanSignaling, ServerData) {
    using namespace perlin::lan;
    using namespace perlin::lan::wire;

    // Discovery format 7 includes editor, hardcore, online and self-signed flags before the login nonce.
    const std::string_view advertisement =
        "0704486f7374a62307312e32362e373005576f726c6402100200010100047465737408";
    std::vector<uint8_t> body{static_cast<uint8_t>(advertisement.size()), 0, 0, 0};
    body.insert(body.end(), advertisement.begin(), advertisement.end());
    Host host;
    EXPECT_TRUE(ParseServerData(body, host)) << "read the advertised protocol and nonce for Bedrock login";
    EXPECT_EQ(host.protocol, 2259);
    EXPECT_EQ(host.level, "World");
    EXPECT_TRUE(host.onlineAuth);
    EXPECT_FALSE(host.selfSignedAuth);
    EXPECT_EQ(host.nonce, "test");
}

TEST(LanSignaling, WritesTheAdvertisementOfAWorld) {
    using namespace perlin::lan;
    using namespace perlin::lan::wire;

    const ServerData world{.name = "server",
                           .version = "1.26.50",
                           .level = "world",
                           .nonce = "nonce",
                           .protocol = 2181,
                           .players = 1,
                           .maxPlayers = 8,
                           .gameType = 2,
                           .hardcore = true,
                           .onlineAuth = true,
                           .selfSignedAuth = true};
    // Byte for byte what other hosts of this format send.
    const std::string_view expected = "0706736572766572"
                                      "8a22"
                                      "07312e32362e3530"
                                      "05776f726c64"
                                      "021004"
                                      "00010101"
                                      "056e6f6e6365"
                                      "08";
    const auto encoded = EncodeServerData(world);
    ASSERT_EQ(encoded.size(), 80);
    EXPECT_EQ(encoded[0], 76);
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), encoded.begin() + 4));
    ServerData back;
    EXPECT_TRUE(ParseServerData(encoded, back));
    EXPECT_EQ(back.name, "server");
    EXPECT_EQ(back.protocol, 2181);
    EXPECT_TRUE(back.hardcore);
    EXPECT_FALSE(back.editor);
    EXPECT_EQ(back.maxPlayers, 8);
    EXPECT_EQ(back.nonce, "nonce");
    auto tampered = Encode({.kind = Response, .sender = 17, .advertisement = encoded});
    Packet decoded;
    EXPECT_TRUE(Decode(tampered, decoded));
    EXPECT_EQ(decoded.advertisement, encoded);
    tampered[40] ^= 1;
    EXPECT_FALSE(Decode(tampered, decoded)) << "a changed datagram is rejected";
}
