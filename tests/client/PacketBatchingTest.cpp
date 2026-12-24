#include "MovementProtocolFixtures.hpp"
#include "network/bedrock/BatchCodec.hpp"
#include "protocol/Packets.hpp"

#include <gtest/gtest.h>

namespace perlin {
    namespace {
        class Capture final : public Transport {
        public:
            explicit Capture(std::vector<std::vector<uint8_t>>& sent) : sent(sent) {}
            void Disconnect() override {
                connected = false;
            }
            bool SendReliable(const std::vector<uint8_t>& data) override {
                sent.push_back(data);
                return true;
            }
            bool SendUnreliable(const std::vector<uint8_t>&) override {
                ADD_FAILURE() << "every batch is reliable";
                return false;
            }
            bool TryReceive(std::vector<uint8_t>&) override {
                return false;
            }
            bool IsConnected() const override {
                return connected;
            }
            std::string LastError() const override {
                return {};
            }
            const NetherNetServerInfo& Info() const override {
                return info;
            }

        private:
            std::vector<std::vector<uint8_t>>& sent;
            bool connected = true;
            NetherNetServerInfo info;
        };

        class PacketBatching : public testing::Test {
        protected:
            void SetUp() override {
                session.Connection().SetProtocol(kBedrockProtocol);
                MovementProtocolTestAccess::SetTransport(session, std::make_unique<Capture>(sent));
            }
            std::vector<uint32_t> Ids(std::vector<uint8_t> batch) {
                std::vector<uint32_t> ids;
                const auto offset = codec.Open(batch, nullptr);
                EXPECT_TRUE(offset && BatchCodec::Split(std::span(batch).subspan(offset.value_or(0)),
                                                        [&](uint32_t id, std::span<const uint8_t>) {
                                                            ids.push_back(id);
                                                        }));
                return ids;
            }
            PacketBatching() {
                codec.EnableCompression(256);
            }
            std::vector<std::vector<uint8_t>> sent;
            BatchCodec codec;
            bedrock::GameSession session;
        };
    }

    TEST_F(PacketBatching, PacketsOfAFrameShareABatch) {
        EXPECT_TRUE(session.SendRaw(113, {1}));
        EXPECT_TRUE(session.SendRaw(144, std::vector<uint8_t>(90, 2)));
        EXPECT_TRUE(session.SendRaw(115, {3}));
        EXPECT_TRUE(sent.empty());
        session.FlushPackets();
        ASSERT_EQ(sent.size(), 1);
        EXPECT_EQ(sent[0].front(), 0xff) << "less than the threshold";
        EXPECT_EQ(Ids(sent[0]), (std::vector<uint32_t>{113, 144, 115}));

        session.FlushPackets();
        EXPECT_EQ(sent.size(), 1) << "an empty frame sends nothing";

        for (int i = 0; i < 4; ++i)
            EXPECT_TRUE(session.SendRaw(144, std::vector<uint8_t>(90, 2)));
        session.FlushPackets();
        ASSERT_EQ(sent.size(), 2);
        EXPECT_EQ(sent[1].front(), 0) << "the threshold counts the whole batch";
        EXPECT_EQ(Ids(sent[1]).size(), 4);
    }

    TEST_F(PacketBatching, ChatNamesThePlayerLikeTheGame) {
        session.Connection().playerName = "Tester";
        session.Connection().onlineCreds.xuid = "2535";
        EXPECT_FALSE(session.SendChat(" \t"));
        EXPECT_TRUE(session.SendChat("  hi "));
        session.FlushPackets();
        ASSERT_EQ(sent.size(), 1);
        const std::vector<uint8_t> expected{0,   1,   1, // no translation, written by a player, chat
                                            6,   'T', 'e', 's', 't', 'e', 'r', 3,
                                            'h', 'i', ' ', 4,   '2', '5', '3', '5', // the XUID of the player
                                            0,   0}; // no platform id, no filtered text
        const auto offset = codec.Open(sent[0], nullptr);
        ASSERT_TRUE(offset);
        EXPECT_TRUE(BatchCodec::Split(std::span(sent[0]).subspan(*offset),
                                      [&](uint32_t id, std::span<const uint8_t> body) {
                                          EXPECT_EQ(id, proto::TextPacket::kId);
                                          EXPECT_EQ(std::vector<uint8_t>(body.begin(), body.end()), expected);
                                      }));
    }

    TEST_F(PacketBatching, QueuedPacketsDoNotReachTheNextServer) {
        EXPECT_TRUE(session.SendRaw(113, {1}));
        session.Disconnect();
        session.FlushPackets();
        EXPECT_FALSE(session.SendRaw(113, {1}));
        session.FlushPackets();
        EXPECT_TRUE(sent.empty());
    }
}
