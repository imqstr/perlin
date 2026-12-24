#include "client/systems/multiplayer/session/NetworkStats.hpp"
#include "network/bedrock/BatchPipeline.hpp"
#include "network/nethernet/ReceiveQueue.hpp"
#include "network/LatencySamples.hpp"
#include <gtest/gtest.h>
#include "network/nethernet/Framing.hpp"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

using namespace perlin;
using namespace std::chrono_literals;

namespace {
    class Fixture final : public Transport {
    public:
        ReceiveQueue queue;
        std::atomic<bool> connected{true};
        std::atomic<int> sent{0};
        std::atomic<bool> holdWait{false}, waiting{false};
        void Disconnect() override {
            connected = false;
            queue.Close();
        }
        bool SendReliable(const std::vector<uint8_t>&) override {
            ++sent;
            return true;
        }
        bool SendUnreliable(const std::vector<uint8_t>& data) override {
            return SendReliable(data);
        }
        bool TryReceive(std::vector<uint8_t>& out) override {
            return queue.Pop(out);
        }
        bool TryReceiveTimed(ReceivedBatch& out) override {
            return queue.Pop(out);
        }
        bool SupportsReceiveWait() const override {
            return true;
        }
        bool WaitForData(std::chrono::milliseconds timeout) override {
            waiting = true;
            while (holdWait)
                std::this_thread::yield();
            return queue.Wait(timeout);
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
        NetherNetServerInfo info;
    };

    void Await(const auto& condition) {
        const auto end = NetworkClock::now() + 3s;
        while (!condition()) {
            EXPECT_LT(NetworkClock::now(), end);
            std::this_thread::sleep_for(1ms);
        }
    }
    PreparedBatch Decode(ReceivedBatch&& in) {
        PreparedBatch out;
        out.bytes = std::move(in.bytes);
        out.received = in.received;
        out.barrier = out.bytes.front() == 250;
        return out;
    }
}
TEST(NetworkLatency, ReceiveTotals) {
    session::NetworkStats stats;
    EXPECT_EQ(stats.ReceiveTotals().packets, 0);
    EXPECT_TRUE(stats.PacketCounts().empty());
    for (uint32_t i = 1; i <= 1000; ++i) {
        EXPECT_EQ(stats.ReceivedBedrockPacket(i, 7), 1);
        EXPECT_EQ(stats.ReceiveTotals().bytes, uint64_t{i} * 7);
        EXPECT_EQ(stats.ReceiveTotals().lastId, i);
    }
    EXPECT_EQ(stats.ReceivedBedrockPacket(42, 3), 2);
    const auto totals = stats.ReceiveTotals();
    EXPECT_EQ(totals.packets, 1001);
    EXPECT_EQ(totals.bytes, 7003);
    EXPECT_EQ(totals.lastId, 42);
    const auto counts = stats.PacketCounts();
    ASSERT_EQ(counts.size(), 1000);
    EXPECT_EQ(counts.at(42), 2);
    stats.SetJavaTotals(9000, 1300);
    EXPECT_EQ(stats.ReceiveTotals().packets, 1300);
    EXPECT_EQ(stats.ReceiveTotals().bytes, 9000);
    EXPECT_EQ(stats.PacketCounts(), counts);
}

TEST(NetworkLatency, PipelineKeepsTheOrder) {
    Fixture net;
    BatchPipeline pipeline;
    EXPECT_TRUE(pipeline.Start(net, Decode));
    for (int i = 0; i < 250; ++i)
        net.queue.Push({static_cast<uint8_t>(i)});
    net.queue.Push({250});
    net.queue.Push({251});
    for (int i = 0; i <= 250; ++i) {
        PreparedBatch batch;
        Await([&] {
            return pipeline.PopOrDecode(net, batch);
        });
        EXPECT_EQ(batch.bytes, std::vector<uint8_t>{static_cast<uint8_t>(i)});
        EXPECT_EQ(batch.barrier, (i == 250));
        EXPECT_GE(batch.ready, batch.received);
    }
    Await([&] {
        return pipeline.Drained();
    });
    pipeline.Stop();
    ReceivedBatch after;
    EXPECT_TRUE(net.TryReceiveTimed(after));
    EXPECT_EQ(after.bytes, std::vector<uint8_t>{251});
}

TEST(NetworkLatency, PopsWhileTheReaderWaits) {
    Fixture net;
    BatchPipeline pipeline;
    net.holdWait = true;
    EXPECT_TRUE(pipeline.Start(net, Decode));
    Await([&] {
        return net.waiting.load();
    });
    // The receive worker is parked. The main thread can take a ready
    // packet without waiting for the worker or adding another frame.
    net.queue.Push({1});
    PreparedBatch packet;
    EXPECT_TRUE(pipeline.PopOrDecode(net, packet));
    EXPECT_EQ(packet.bytes, std::vector<uint8_t>{1});
    net.holdWait = false;
    net.Disconnect();
    pipeline.Stop();
}

TEST(NetworkLatency, WaitsForThePacketBeingDecoded) {
    Fixture net;
    BatchPipeline pipeline;
    std::atomic<bool> decoding{false}, release{false};
    EXPECT_TRUE(pipeline.Start(net, [&](ReceivedBatch&& in) {
        decoding = true;
        while (!release)
            std::this_thread::yield();
        return Decode(std::move(in));
    }));
    net.queue.Push({1});
    Await([&] {
        return decoding.load();
    });
    net.queue.Push({2});
    PreparedBatch packet;
    // An in-flight older decode must not block input or allow packet 2
    // to overtake packet 1. Sending does not use the receive gate.
    EXPECT_FALSE(pipeline.PopOrDecode(net, packet));
    EXPECT_TRUE(net.SendReliable({9}));
    EXPECT_EQ(net.sent, 1);
    release = true;
    Await([&] {
        return pipeline.PopOrDecode(net, packet);
    });
    EXPECT_EQ(packet.bytes, std::vector<uint8_t>{1});
    Await([&] {
        return pipeline.PopOrDecode(net, packet);
    });
    EXPECT_EQ(packet.bytes, std::vector<uint8_t>{2});
    net.Disconnect();
    pipeline.Stop();
}

TEST(NetworkLatency, FragmentsRoundTrip) {
    std::vector<uint8_t> data(nethernet::kFragmentSize * 2 + 17, 0x4a), rebuilt;
    int expected = 2;
    nethernet::FragmentAssembler assembler;
    EXPECT_TRUE(nethernet::SendFragments(data, nethernet::kFragmentSize,
                                         [&](uint8_t remaining, std::span<const uint8_t> payload) {
                                             EXPECT_EQ(remaining, expected--);
                                             std::vector<uint8_t> message{remaining};
                                             message.insert(message.end(), payload.begin(), payload.end());
                                             EXPECT_EQ(assembler.Push(message, rebuilt), remaining == 0);
                                         }));
    EXPECT_EQ(nethernet::FragmentSizeFor(1000), 999);
    EXPECT_GT(nethernet::FragmentSizeFor(0), 1000);
    EXPECT_EQ(expected, -1);
    EXPECT_EQ(rebuilt, data);
}

TEST(NetworkLatency, FragmentsOutOfTurnAreMalformed) {
    std::vector<uint8_t> whole;
    nethernet::FragmentAssembler inOrder;
    EXPECT_FALSE(inOrder.Push(std::vector<uint8_t>{2, 10}, whole));
    EXPECT_FALSE(inOrder.Push(std::vector<uint8_t>{1, 11}, whole));
    EXPECT_TRUE(inOrder.Push(std::vector<uint8_t>{0, 12}, whole));
    EXPECT_EQ(whole, (std::vector<uint8_t>{10, 11, 12}));
    EXPECT_FALSE(inOrder.Push(std::vector<uint8_t>{1, 13}, whole)) << "the next message counts anew";
    EXPECT_FALSE(inOrder.Malformed());

    nethernet::FragmentAssembler skipped;
    EXPECT_FALSE(skipped.Push(std::vector<uint8_t>{2, 10}, whole));
    EXPECT_FALSE(skipped.Push(std::vector<uint8_t>{0, 12}, whole));
    EXPECT_TRUE(skipped.Malformed());
    EXPECT_FALSE(skipped.Push(std::vector<uint8_t>{0, 12}, whole));

    nethernet::FragmentAssembler empty;
    EXPECT_FALSE(empty.Push(std::vector<uint8_t>{0}, whole));
    EXPECT_TRUE(empty.Malformed());
}

TEST(NetworkLatency, AMessageHasAtMost255Fragments) {
    int sent = 0;
    const auto count = [&](uint8_t, std::span<const uint8_t>) {
        ++sent;
    };
    EXPECT_TRUE(nethernet::SendFragments(std::vector<uint8_t>(255 * 10), 10, count));
    EXPECT_EQ(sent, 255);
    EXPECT_FALSE(nethernet::SendFragments(std::vector<uint8_t>(255 * 10 + 1), 10, count));
    EXPECT_EQ(sent, 255);
}
