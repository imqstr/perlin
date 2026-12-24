#include "network/nethernet/PeerChannel.hpp"

#include "impl/datachannel.hpp"
#include "impl/sctptransport.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {
    using Bytes = std::vector<uint8_t>;

    enum ChunkType : uint8_t {
        Data = 0,
        Init = 1,
        InitAck = 2,
        Sack = 3,
        Heartbeat = 4,
        Abort = 6,
        Shutdown = 7,
        CookieEcho = 10,
        CookieAck = 11,
        ReConfig = 130,
    };

    struct Chunk {
        uint8_t type = 0, flags = 0;
        Bytes body;
    };

    struct Datagram {
        Clock::time_point sent;
        size_t size = 0;
        uint32_t checksum = 0;
        unsigned int priority = 0;
        std::vector<Chunk> chunks;
    };

    uint32_t Number(const Bytes& bytes, size_t at, size_t size) {
        uint32_t value = 0;
        for (size_t i = 0; i < size; ++i)
            value = value << 8 | bytes.at(at + i);
        return value;
    }

    size_t Padded(size_t size) {
        return (size + 3) & ~size_t{3};
    }

    Datagram Parse(const Bytes& packet) {
        Datagram out{Clock::now(), packet.size(), Number(packet, 8, 4), 0, {}};
        for (size_t at = 12; at + 4 <= packet.size();) {
            const size_t size = Number(packet, at + 2, 2);
            out.chunks.push_back(
                {packet[at], packet[at + 1], Bytes(packet.begin() + at + 4, packet.begin() + at + size)});
            at += Padded(size);
        }
        return out;
    }

    // One end of a line without encryption. It keeps what its owner sends.
    class Wire final : public rtc::impl::Transport {
    public:
        ~Wire() override {
            Close();
        }
        void Close() {
            {
                std::lock_guard lock(mutex);
                stopping = true;
            }
            changed.notify_all();
            if (worker.joinable())
                worker.join();
        }
        void Open(Wire& to) {
            worker = std::thread([this, &to] {
                std::unique_lock lock(mutex);
                while (!stopping) {
                    if (queue.empty()) {
                        changed.wait(lock);
                        continue;
                    }
                    const auto message = std::move(queue.front());
                    queue.pop_front();
                    lock.unlock();
                    to.recv(message);
                    lock.lock();
                }
            });
        }
        bool send(rtc::message_ptr message) override {
            const auto* bytes = reinterpret_cast<const uint8_t*>(message->data());
            std::lock_guard lock(mutex);
            sent.push_back(Parse({bytes, bytes + message->size()}));
            sent.back().priority = message->dscp;
            if (!lose || !lose(sent.back()))
                queue.push_back(std::move(message));
            changed.notify_all();
            return true;
        }
        std::vector<Datagram> Sent() {
            std::lock_guard lock(mutex);
            return sent;
        }
        // The datagrams for which it returns true never arrive.
        void Lose(std::function<bool(const Datagram&)> which) {
            std::lock_guard lock(mutex);
            lose = std::move(which);
        }

    private:
        std::function<bool(const Datagram&)> lose;
        std::mutex mutex;
        std::condition_variable changed;
        std::deque<rtc::message_ptr> queue;
        std::vector<Datagram> sent;
        bool stopping = false;
        std::thread worker;
    };

    struct Peer {
        std::shared_ptr<Wire> wire = std::make_shared<Wire>();
        std::mutex mutex;
        std::vector<rtc::message_ptr> received;
        std::shared_ptr<rtc::impl::SctpTransport> sctp;

        Peer() {
            rtc::Configuration config;
            config.maxMessageSize = 262144;
            sctp = std::make_shared<rtc::impl::SctpTransport>(
                wire, config, rtc::impl::SctpTransport::Ports{},
                [this](rtc::message_ptr message) {
                    std::lock_guard lock(mutex);
                    if (message)
                        received.push_back(std::move(message));
                },
                [](uint16_t, size_t) {}, [](rtc::impl::Transport::State) {});
        }
        bool Up() const {
            return sctp->state() == rtc::impl::Transport::State::Connected;
        }
        size_t Received() {
            std::lock_guard lock(mutex);
            return received.size();
        }
        std::vector<Chunk> Sent(uint8_t type) {
            std::vector<Chunk> out;
            for (const Datagram& packet : wire->Sent())
                for (const Chunk& chunk : packet.chunks)
                    if (chunk.type == type)
                        out.push_back(chunk);
            return out;
        }
    };

    bool Await(const auto& condition, std::chrono::milliseconds limit = 5s) {
        const auto end = Clock::now() + limit;
        while (!condition()) {
            if (Clock::now() > end)
                return false;
            std::this_thread::sleep_for(1ms);
        }
        return true;
    }

    struct Parameter {
        uint16_t type = 0;
        Bytes value;
        bool operator==(const Parameter&) const = default;
    };

    // The parameters behind the fixed part of an INIT or INIT ACK.
    std::vector<Parameter> Parameters(const Chunk& chunk) {
        std::vector<Parameter> out;
        for (size_t at = 16; at + 4 <= chunk.body.size();) {
            const size_t size = Number(chunk.body, at + 2, 2);
            out.push_back({uint16_t(Number(chunk.body, at, 2)),
                           Bytes(chunk.body.begin() + at + 4, chunk.body.begin() + at + size)});
            at += Padded(size);
        }
        return out;
    }

    class SctpWire : public testing::Test {
    protected:
        static void SetUpTestSuite() {
            rtc::SetSctpSettings(perlin::nethernet::PeerSctpSettings());
            rtc::Preload();
        }
        void Connect() {
            client.wire->Open(*server.wire);
            server.wire->Open(*client.wire);
            client.sctp->start();
            server.sctp->start();
            ASSERT_TRUE(Await([&] {
                return client.Up() && server.Up();
            }));
        }
        std::shared_ptr<rtc::impl::DataChannel> OpenChannel(uint16_t stream, const std::string& label,
                                                            const rtc::Reliability& reliability = {}) {
            const auto channel = std::make_shared<rtc::impl::OutgoingDataChannel>(
                std::weak_ptr<rtc::impl::PeerConnection>{}, label, "", reliability);
            channels.push_back(channel);
            channel->assignStream(stream);
            channel->open(client.sctp);
            return channel;
        }
        void TearDown() override {
            for (Peer* peer : {&client, &server})
                if (peer->sctp)
                    peer->sctp->stop();
            client.wire->Close();
            server.wire->Close();
        }
        Peer client, server;
        std::vector<std::shared_ptr<rtc::impl::DataChannel>> channels;
    };
}

TEST_F(SctpWire, InitOffersTheGamesLimitsAndExtensions) {
    Connect();
    const std::vector<Parameter> offered{{0xC000, {}}, {0x8008, {ReConfig, 0xC0}}};
    for (Peer* peer : {&client, &server}) {
        const auto sent = peer->Sent(Init);
        ASSERT_EQ(sent.size(), 1);
        EXPECT_EQ(sent[0].flags, 0);
        EXPECT_EQ(Number(sent[0].body, 4, 4), 5 * 1024 * 1024);
        EXPECT_EQ(Number(sent[0].body, 8, 2), 65535);
        EXPECT_EQ(Number(sent[0].body, 10, 2), 65535);
        EXPECT_EQ(Parameters(sent[0]), offered);
        EXPECT_EQ(peer->wire->Sent().front().size, 44);
    }
}

TEST_F(SctpWire, InitAckStartsWithTheCookie) {
    Connect();
    for (Peer* peer : {&client, &server}) {
        for (const Chunk& answer : peer->Sent(InitAck)) {
            EXPECT_EQ(Number(answer.body, 4, 4), 5 * 1024 * 1024);
            EXPECT_EQ(Number(answer.body, 8, 2), 65535);
            EXPECT_EQ(Number(answer.body, 10, 2), 65535);
            const auto parameters = Parameters(answer);
            ASSERT_EQ(parameters.size(), 3);
            EXPECT_EQ(parameters[0].type, 7);
            EXPECT_EQ(parameters[1], (Parameter{0xC000, {}}));
            EXPECT_EQ(parameters[2], (Parameter{0x8008, {ReConfig, 0xC0}}));
        }
    }
    EXPECT_FALSE(client.Sent(InitAck).empty() && server.Sent(InitAck).empty());
}

TEST_F(SctpWire, EveryPacketHasAChecksumAndNoPriorityMark) {
    Connect();
    OpenChannel(0, "ReliableDataChannel")->outgoing(rtc::make_message(size_t(5000), rtc::Message::Binary, 0));
    ASSERT_TRUE(Await([&] {
        return server.Received() == 2;
    }));
    for (Peer* peer : {&client, &server})
        for (const Datagram& packet : peer->wire->Sent()) {
            EXPECT_NE(packet.checksum, 0);
            EXPECT_EQ(packet.priority, 0);
        }
}

TEST_F(SctpWire, ChannelsOpenLikeTheGames) {
    Connect();
    rtc::Reliability unreliable;
    unreliable.unordered = true;
    unreliable.maxRetransmits = 0u;
    // The answer to the open message never comes here. The game sends without it.
    EXPECT_TRUE(OpenChannel(0, "ReliableDataChannel")->isOpen());
    EXPECT_FALSE(OpenChannel(2, "UnreliableDataChannel", unreliable)->isOpen());
    ASSERT_TRUE(Await([&] {
        return server.Received() == 2;
    }));
    const auto body = [](const Chunk& chunk) {
        return Bytes(chunk.body.begin() + 4, chunk.body.end());
    };
    const auto open = [](uint8_t stream, Bytes kind, const std::string& label) {
        Bytes out{0, stream, 0, 0, 0, 0, 0, 50, 3};
        out.insert(out.end(), kind.begin(), kind.end());
        out.insert(out.end(), {1, 0, 0, 0, 0, 0, 0, uint8_t(label.size()), 0, 0});
        out.insert(out.end(), label.begin(), label.end());
        return out;
    };
    const auto sent = client.Sent(Data);
    ASSERT_EQ(sent.size(), 2);
    EXPECT_EQ(body(sent[0]), open(0, {0}, "ReliableDataChannel"));
    EXPECT_EQ(body(sent[1]), open(2, {0x81}, "UnreliableDataChannel"));
    // Whole and ordered.
    EXPECT_EQ(sent[0].flags, 3);
    EXPECT_EQ(sent[1].flags, 3);
}

TEST_F(SctpWire, LongMessagesLeaveInBurstsOfFour) {
    Connect();
    const auto channel = OpenChannel(0, "ReliableDataChannel");
    ASSERT_TRUE(Await([&] {
        return !server.Sent(Sack).empty();
    }));
    std::this_thread::sleep_for(50ms); // until the client has read it
    server.wire->Lose([](const Datagram&) {
        return true;
    });
    channel->outgoing(rtc::make_message(size_t(40000), rtc::Message::Binary, 0));
    std::this_thread::sleep_for(100ms);
    const auto packets = client.wire->Sent();
    std::vector<size_t> sizes;
    for (const Datagram& packet : packets)
        if (packet.chunks.front().type == Data)
            sizes.push_back(packet.size);
    EXPECT_EQ(sizes, (std::vector<size_t>{60, 1188, 1188, 1188, 1188}));
}

TEST_F(SctpWire, LongMessagesArriveWhole) {
    Connect();
    rtc::binary large(262144);
    for (size_t i = 0; i < large.size(); ++i)
        large[i] = std::byte(i * 31 >> 3);
    client.sctp->send(rtc::make_message(large.begin(), large.end(), rtc::Message::Binary, 0));
    ASSERT_TRUE(Await([&] {
        return server.Received() == 1;
    }));
    std::lock_guard lock(server.mutex);
    EXPECT_TRUE(std::ranges::equal(*server.received[0], large));
}

TEST_F(SctpWire, ALonelyMessageIsAcknowledgedAfterAWhile) {
    Connect();
    const auto channel = OpenChannel(0, "ReliableDataChannel");
    ASSERT_TRUE(Await([&] {
        return server.Sent(Sack).size() == 1;
    }));
    const auto started = Clock::now();
    channel->outgoing(rtc::make_message(size_t(20), rtc::Message::Binary, 0));
    ASSERT_TRUE(Await([&] {
        return server.Sent(Sack).size() == 2;
    }));
    EXPECT_GT(Clock::now() - started, 150ms);
    EXPECT_LT(Clock::now() - started, 350ms);
    EXPECT_EQ(client.Sent(Data).size(), 2) << "the message is not repeated while the answer waits";
}

TEST_F(SctpWire, CloseIsAnAbortWithAReason) {
    Connect();
    OpenChannel(0, "ReliableDataChannel");
    client.sctp->stop();
    ASSERT_TRUE(Await([&] {
        return !client.Up() && !server.Up();
    }));
    const std::string reason = "Close called";
    Bytes cause{0, 12, 0, 16};
    cause.insert(cause.end(), reason.begin(), reason.end());
    const auto aborts = client.Sent(Abort);
    ASSERT_EQ(aborts.size(), 1);
    EXPECT_EQ(aborts[0].flags, 0);
    EXPECT_EQ(aborts[0].body, cause);
    EXPECT_TRUE(client.Sent(Shutdown).empty());
    EXPECT_TRUE(client.Sent(ReConfig).empty());
}

TEST_F(SctpWire, CloseLetsTheLastMessageArrive) {
    Connect();
    client.sctp->send(rtc::make_message(size_t(100000), rtc::Message::Binary, 0));
    client.sctp->stop();
    ASSERT_TRUE(Await([&] {
        return !server.Up();
    }));
    EXPECT_EQ(server.Received(), 1);
}

TEST_F(SctpWire, DroppingAConnectionAbortsIt) {
    Connect();
    server.wire->Lose([](const Datagram&) {
        return true;
    });
    client.sctp->send(rtc::make_message(size_t(100), rtc::Message::Binary, 0));
    client.sctp->stop();
    EXPECT_TRUE(client.Sent(Abort).empty());
    client.sctp.reset();
    ASSERT_TRUE(Await([&] {
        return client.Sent(Abort).size() == 1;
    }));
    EXPECT_EQ(client.Sent(Abort)[0].body.size(), 16);
}

TEST_F(SctpWire, OneLostInitDoesNotDelayTheConnection) {
    client.wire->Lose([](const Datagram& packet) {
        return packet.chunks.front().type == Init;
    });
    const auto started = Clock::now();
    Connect();
    EXPECT_LT(Clock::now() - started, 200ms);
}
