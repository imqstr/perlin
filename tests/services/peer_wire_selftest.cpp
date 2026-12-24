#include "network/nethernet/PeerChannel.hpp"
#include "../support/PeerLink.hpp"

#include <gtest/gtest.h>
#include <openssl/x509.h>

#include <algorithm>
#include <map>
#include <set>
#include <span>

using namespace perlin::test;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {
    using Bytes = std::span<const uint8_t>;

    uint32_t Number(Bytes bytes) {
        uint32_t value = 0;
        for (const uint8_t byte : bytes)
            value = value << 8 | byte;
        return value;
    }

    // Reads big endian numbers and blocks from the front.
    struct Reader {
        Bytes rest;
        Bytes Take(size_t size) {
            size = std::min(size, rest.size());
            const auto taken = rest.first(size);
            rest = rest.subspan(size);
            return taken;
        }
        uint32_t Read(size_t size) {
            return Number(Take(size));
        }
        Reader Block(size_t lengthSize) {
            return {Take(Read(lengthSize))};
        }
        std::vector<uint32_t> Numbers(size_t size) {
            std::vector<uint32_t> numbers;
            while (!rest.empty())
                numbers.push_back(Read(size));
            return numbers;
        }
    };

    struct RouteCheck {
        uint32_t type = 0;
        Datagram transaction;
        std::vector<uint32_t> order;
        std::map<uint32_t, Datagram> attributes;

        explicit RouteCheck(const Datagram& datagram) {
            Reader reader{datagram};
            type = reader.Read(2);
            reader.Take(6);
            const auto id = reader.Take(12);
            transaction.assign(id.begin(), id.end());
            while (reader.rest.size() >= 4) {
                const auto attribute = reader.Read(2);
                const auto length = reader.Read(2);
                const auto value = reader.Take(length);
                reader.Take((4 - length % 4) % 4);
                order.push_back(attribute);
                attributes[attribute].assign(value.begin(), value.end());
            }
        }
    };
    constexpr uint32_t kRequest = 0x0001, kAnswer = 0x0101;

    // The first message of each type in the handshake of one side.
    std::map<uint32_t, Datagram> HandshakeMessages(const std::vector<Datagram>& datagrams) {
        std::map<uint32_t, Datagram> messages;
        for (const auto& datagram : datagrams) {
            Reader records{datagram};
            while (records.rest.size() > 13) {
                const auto recordType = records.Read(1);
                records.Take(2);
                const auto epoch = records.Read(2);
                records.Take(6);
                Reader record = records.Block(2);
                if (recordType != 22 || epoch != 0)
                    continue;
                const auto type = record.Read(1);
                const auto length = record.Read(3);
                record.Take(8);
                const auto body = record.Take(length);
                messages.try_emplace(type, body.begin(), body.end());
            }
        }
        return messages;
    }

    struct Hello {
        uint32_t version = 0;
        size_t sessionId = 0;
        std::vector<uint32_t> ciphers;
        std::vector<uint32_t> extensionOrder;
        std::map<uint32_t, Datagram> extensions;

        Hello(const Datagram& body, bool client) {
            Reader reader{body};
            version = reader.Read(2);
            reader.Take(32);
            sessionId = reader.Block(1).rest.size();
            if (client) {
                reader.Block(1); // cookie
                ciphers = reader.Block(2).Numbers(2);
                reader.Block(1); // compression
            } else {
                ciphers = {reader.Read(2)};
                reader.Read(1);
            }
            Reader list = reader.Block(2);
            while (list.rest.size() >= 4) {
                const auto type = list.Read(2);
                const auto value = list.Block(2).rest;
                extensionOrder.push_back(type);
                extensions[type].assign(value.begin(), value.end());
            }
        }
    };
    constexpr uint32_t kClientHello = 1, kServerHello = 2, kCertificate = 11, kServerKeyExchange = 12;

    // What both sides of one connection sent.
    struct Conversation {
        std::string offer;
        std::vector<std::pair<Clock::time_point, RouteCheck>> checks;
        std::vector<RouteCheck> answers;
        std::vector<Datagram> fromOfferer, fromAnswerer;
        int elapsed = -1;

        Conversation() {
            rtc::SetSctpSettings(perlin::nethernet::PeerSctpSettings());
            PeerLink link([&](Side sender, const Datagram& datagram) -> std::vector<Datagram> {
                const bool offerer = sender == Side::Offerer;
                if (!IsRouteCheck(datagram)) {
                    (offerer ? fromOfferer : fromAnswerer).push_back(datagram);
                } else if (const RouteCheck check(datagram); offerer && check.type == kRequest) {
                    checks.emplace_back(Clock::now(), check);
                } else if (offerer && check.type == kAnswer) {
                    answers.push_back(check);
                }
                return {datagram};
            });
            elapsed = link.Connect(1300ms);
            offer = link.offer;
        }
    };

    const Conversation& Recorded() {
        static const Conversation conversation;
        return conversation;
    }

    std::string Line(const std::string& text, const std::string& prefix) {
        const size_t start = text.find(prefix);
        if (start == std::string::npos)
            return {};
        return text.substr(start, text.find_first_of("\r\n", start) - start);
    }

    std::vector<uint32_t> KeyExchangeGroups(const Hello& hello) {
        return Reader{hello.extensions.at(10)}.Block(2).Numbers(2);
    }
}

TEST(PeerWire, OfferDescribesTheRoute) {
    const auto& offer = Recorded().offer;
    EXPECT_EQ(Line(offer, "a=ice-ufrag:").size(), std::string("a=ice-ufrag:").size() + 4);
    EXPECT_EQ(Line(offer, "a=ice-pwd:").size(), std::string("a=ice-pwd:").size() + 24);
    const std::regex candidate(
        R"(a=candidate:\d+ 1 udp 2122260223 127\.0\.0\.1 \d+ typ host generation 0 network-id 1( network-cost \d+)?)");
    const auto line = Line(offer, "a=candidate:");
    EXPECT_TRUE(std::regex_match(line, candidate)) << line;
}

TEST(PeerWire, FirstCheckNominatesAndNamesTheNetwork) {
    const auto& conversation = Recorded();
    ASSERT_FALSE(conversation.checks.empty());
    const auto& check = conversation.checks.front().second;
    EXPECT_EQ(check.order, (std::vector<uint32_t>{0x0006, 0xC057, 0x802A, 0x0025, 0x0024, 0x0008, 0x8028}));
    EXPECT_EQ(Number(check.attributes.at(0xC057)) >> 16, 1u);
    EXPECT_EQ(Number(check.attributes.at(0x0024)), 110u << 24 | (2122260223u & 0x00FFFFFF));
    std::smatch cost;
    const auto line = Line(conversation.offer, "a=candidate:");
    const uint32_t offered =
        std::regex_search(line, cost, std::regex("network-cost (\\d+)")) ? uint32_t(std::stoul(cost[1])) : 0;
    EXPECT_EQ(Number(check.attributes.at(0xC057)) & 0xFFFF, offered);
}

TEST(PeerWire, AnswersCarryNothingButTheAddress) {
    ASSERT_FALSE(Recorded().answers.empty());
    for (const auto& answer : Recorded().answers)
        EXPECT_EQ(answer.order, (std::vector<uint32_t>{0x0020, 0x0008, 0x8028}));
}

TEST(PeerWire, ChecksStartFastAndSlowDown) {
    const auto& checks = Recorded().checks;
    ASSERT_GE(checks.size(), 4u);
    std::set<Datagram> transactions;
    for (const auto& [time, check] : checks)
        transactions.insert(check.transaction);
    EXPECT_EQ(transactions.size(), checks.size());
    const auto since = [&](size_t from, size_t to) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(checks[to].first - checks[from].first)
            .count();
    };
    EXPECT_GE(since(0, 2), 60);
    EXPECT_LT(since(0, 2), 400);
    EXPECT_GE(since(2, 3), 600);
}

TEST(PeerWire, ServerHelloIsTheOneOfTheGame) {
    const auto messages = HandshakeMessages(Recorded().fromOfferer);
    ASSERT_TRUE(messages.contains(kServerHello));
    const Hello hello(messages.at(kServerHello), false);
    EXPECT_EQ(hello.version, 0xFEFDu);
    EXPECT_EQ(hello.sessionId, 32u);
    EXPECT_EQ(hello.extensionOrder, (std::vector<uint32_t>{65281, 11, 14, 23}));
    EXPECT_EQ(hello.extensions.at(11).size(), 4u);
    EXPECT_EQ(hello.extensions.at(14), (Datagram{0, 2, 0, 1, 0}));
    ASSERT_TRUE(messages.contains(kServerKeyExchange));
    const auto& exchange = messages.at(kServerKeyExchange);
    EXPECT_EQ(Number(Bytes(exchange).first(3)), 0x03001Du) << "X25519 on a named curve";
}

TEST(PeerWire, ClientHelloIsTheOneOfTheGame) {
    const auto messages = HandshakeMessages(Recorded().fromAnswerer);
    ASSERT_TRUE(messages.contains(kClientHello));
    const Hello hello(messages.at(kClientHello), true);
    EXPECT_EQ(hello.version, 0xFEFDu);
    EXPECT_EQ(hello.sessionId, 0u);
    EXPECT_FALSE(hello.extensions.contains(35)) << "session ticket";
    EXPECT_EQ(KeyExchangeGroups(hello), (std::vector<uint32_t>{0x1D, 0x17, 0x1E, 0x18, 0x19}));
    EXPECT_EQ(hello.extensions.at(14), (Datagram{0, 6, 0, 1, 0, 8, 0, 7, 0}));
    const auto offers = [&](uint32_t cipher) {
        return std::ranges::contains(hello.ciphers, cipher);
    };
    EXPECT_TRUE(offers(0xC02B));
    EXPECT_TRUE(offers(0xC009));
    EXPECT_FALSE(offers(0xC02C)) << "AES-256-GCM";
}

TEST(PeerWire, CertificateIsTheOneOfTheGame) {
    const auto messages = HandshakeMessages(Recorded().fromOfferer);
    ASSERT_TRUE(messages.contains(kCertificate));
    Reader chain = Reader{messages.at(kCertificate)}.Block(3);
    const auto der = chain.Block(3).rest;
    const uint8_t* cursor = der.data();
    const std::unique_ptr<X509, decltype(&X509_free)> certificate(
        d2i_X509(nullptr, &cursor, long(der.size())), X509_free);
    ASSERT_TRUE(certificate);
    EXPECT_EQ(X509_get_version(certificate.get()), 2);
    EXPECT_EQ(ASN1_STRING_length(X509_get0_serialNumber(certificate.get())), 8);
    int days = 0, seconds = 0;
    ASN1_TIME_diff(&days, &seconds, X509_get0_notBefore(certificate.get()),
                   X509_get0_notAfter(certificate.get()));
    EXPECT_EQ(days, 31);
    EXPECT_EQ(seconds, 0);
    const auto* subject = X509_get_subject_name(certificate.get());
    ASSERT_EQ(X509_NAME_entry_count(subject), 1);
    const auto* name = X509_NAME_ENTRY_get_data(X509_NAME_get_entry(subject, 0));
    EXPECT_EQ(ASN1_STRING_type(name), V_ASN1_UTF8STRING);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(ASN1_STRING_get0_data(name)),
                          size_t(ASN1_STRING_length(name))),
              "WebRTC");
}

TEST(PeerWire, SilentRouteIsCheckedUntilItAnswers) {
    const auto started = Clock::now();
    std::set<Datagram> transactions;
    PeerLink link([&](Side sender, const Datagram& datagram) -> std::vector<Datagram> {
        if (Clock::now() - started > 1s)
            return {datagram};
        if (const RouteCheck check(datagram); sender == Side::Offerer && check.type == kRequest)
            transactions.insert(check.transaction);
        return {};
    });
    EXPECT_GE(link.Connect(), 0);
    EXPECT_GE(transactions.size(), 12u);
    EXPECT_LE(transactions.size(), 21u);
}

TEST(PeerWire, LitePeerIsNominatedOnceItAnswered) {
    std::vector<RouteCheck> checks;
    PeerLink link([&](Side sender, const Datagram& datagram) -> std::vector<Datagram> {
        if (const RouteCheck check(datagram); sender == Side::Offerer && check.type == kRequest)
            checks.push_back(check);
        return {datagram};
    });
    const int elapsed = link.Connect(200ms, "a=ice-lite\r\n");
    EXPECT_GE(elapsed, 0);
    EXPECT_LT(elapsed, 900);
    ASSERT_GE(checks.size(), 2u);
    EXPECT_FALSE(checks[0].attributes.contains(0x0025));
    EXPECT_TRUE(checks[1].attributes.contains(0x0025));
}

TEST(PeerWire, MappedCandidateNamesItsBase) {
    const Socket server;
    std::atomic<bool> stopping{false};
    std::thread mapping([&] {
        pollfd ready{server.fd, POLLIN, 0};
        while (!stopping) {
            if (poll(&ready, 1, 20) <= 0)
                continue;
            Datagram request(1024);
            sockaddr_in from{};
            socklen_t size = sizeof(from);
            if (recvfrom(server.fd, request.data(), request.size(), 0, reinterpret_cast<sockaddr*>(&from),
                         &size) < 20)
                continue;
            // 203.0.113.7:5000
            Datagram answer{1, 1, 0, 12};
            answer.insert(answer.end(), request.begin() + 4, request.begin() + 20);
            for (const int byte :
                 {0, 0x20, 0, 8, 0, 1, 0x13 ^ 0x21, 0x88 ^ 0x12, 203 ^ 0x21, 0x12, 113 ^ 0xA4, 7 ^ 0x42})
                answer.push_back(uint8_t(byte));
            server.Send(answer, ntohs(from.sin_port));
        }
    });
    rtc::Configuration config;
    config.bindAddress = "127.0.0.1";
    config.disableAutoNegotiation = true;
    config.iceServers.emplace_back("127.0.0.1", server.port);
    Event ready;
    rtc::PeerConnection peer(config);
    peer.onGatheringStateChange([&](rtc::PeerConnection::GatheringState state) {
        if (state == rtc::PeerConnection::GatheringState::Complete)
            ready.Set();
    });
    const auto channel = peer.createDataChannel("ReliableDataChannel");
    peer.setLocalDescription();
    EXPECT_TRUE(ready.Wait(5s));
    const std::string offer(*peer.localDescription());
    peer.close();
    stopping = true;
    mapping.join();

    std::smatch host, mapped;
    ASSERT_TRUE(
        std::regex_search(offer, host, std::regex(R"(a=candidate:(\d+) \S+ udp \d+ \S+ (\d+) typ host)")));
    ASSERT_TRUE(std::regex_search(
        offer, mapped,
        std::regex(
            R"(a=candidate:(\d+) 1 udp 1686052607 203\.0\.113\.7 5000 typ srflx raddr 127\.0\.0\.1 rport (\d+) generation 0 network-id 1)")))
        << offer;
    EXPECT_EQ(host[2], mapped[2]);
    EXPECT_NE(host[1], mapped[1]) << "one foundation per type";
}

// The peer starts the handshake as soon as it is nominated, which can overtake its answer to our check.
TEST(PeerWire, HandshakeMayOvertakeTheAnswer) {
    rtc::SetSctpSettings(perlin::nethernet::PeerSctpSettings());
    std::vector<Datagram> held;
    int hellos = 0;
    bool started = false;
    PeerLink link([&](Side sender, const Datagram& datagram) -> std::vector<Datagram> {
        if (sender == Side::Offerer)
            return {datagram};
        if (!IsRouteCheck(datagram)) {
            hellos += HandshakeMessages({datagram}).contains(kClientHello);
            std::vector<Datagram> passed{datagram};
            if (!started)
                passed.insert(passed.end(), held.begin(), held.end());
            started = true;
            return passed;
        }
        if (!started && RouteCheck(datagram).type == kAnswer) {
            held.push_back(datagram);
            return {};
        }
        return {datagram};
    });
    EXPECT_GE(link.Connect(), 0);
    EXPECT_EQ(hellos, 1) << "the first hello was thrown away";
}
