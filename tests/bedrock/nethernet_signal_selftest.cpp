#include "network/nethernet/Signal.hpp"

#include <gtest/gtest.h>
#include <cstdlib>
#include <random>
#include <sstream>
#include <thread>

using namespace perlin::nethernet;

namespace {

    std::string RefStrip(const std::string& sdp) {
        std::istringstream in(sdp);
        std::string line, out;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.starts_with("a=identity"))
                continue;
            out += line + "\r\n";
        }
        return out;
    }

    void RefHandler(const std::string& hostId, const std::string& idText, const std::string& from,
                    const std::string& text, std::optional<Signal>& out) {
        std::string lower = from;
        for (char& c : lower)
            if (c >= 'A' && c <= 'Z')
                c = char(c - 'A' + 'a');
        if (lower != hostId)
            return;
        const size_t a = text.find(' ');
        const size_t b = a == std::string::npos ? a : text.find(' ', a + 1);
        if (b == std::string::npos || text.substr(a + 1, b - a - 1) != idText)
            return;
        out = Signal{text.substr(0, a), text.substr(b + 1), idText};
    }
}

TEST(NetherNetSignal, StripsIdentityLines) {
    std::mt19937 rng(7);
    const char alphabet[] = "ab \r\n=:identity1";
    auto randStr = [&](int n) {
        std::string s;
        for (int i = 0; i < n; i++)
            s.push_back(alphabet[rng() % (sizeof(alphabet) - 1)]);
        return s;
    };
    for (int i = 0; i < 20000; i++) {
        std::string s = randStr(int(rng() % 40));
        if (rng() % 3 == 0)
            s += "\r\na=identity:x\r\n" + randStr(5);
        EXPECT_EQ(StripIdentityLines(s), RefStrip(s));
    }

    EXPECT_EQ(StripIdentityLines("v=0\r\na=identity:abc\r\nm=x\r\n"), "v=0\r\nm=x\r\n");
}

TEST(NetherNetSignal, WritesTheOfferOfTheGame) {
    const auto offer = [](const std::string& candidates) {
        return GameOffer("v=0\r\no=rtc 1 0 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\na=msid-semantic:WMS *\r\n"
                         "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP4 0.0.0.0\r\na=mid:0\r\n"
                         "a=sendrecv\r\na=sctp-port:5000\r\na=max-message-size:262144\r\na=setup:actpass\r\n"
                         "a=ice-ufrag:abcd\r\na=ice-pwd:efgh\r\na=fingerprint:sha-256 AA:BB\r\n" +
                             candidates + "a=end-of-candidates\r\n",
                         77);
    };
    const std::string v6 = "a=candidate:1 1 udp 9 2001:db8::1 5001 typ host generation 0\r\n";
    const std::string v4 = "a=candidate:2 1 udp 8 192.0.2.1 5002 typ host generation 0\r\n";
    const std::string relay = "a=candidate:3 1 udp 1 192.0.2.9 5003 typ relay raddr 0.0.0.0 rport 0\r\n";
    EXPECT_EQ(offer(v6 + "a=candidate:2 1 udp 8 192.0.2.1 5002 typ host generation 0\r\r\n"),
              "v=0\r\no=- 77 2 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\na=group:BUNDLE 0\r\n"
              "a=extmap-allow-mixed\r\na=msid-semantic: WMS\r\n"
              "m=application 5002 UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP4 192.0.2.1\r\n" +
                  v6 + v4 +
                  "a=ice-ufrag:abcd\r\na=ice-pwd:efgh\r\na=ice-options:trickle\r\n"
                  "a=fingerprint:sha-256 AA:BB\r\na=setup:actpass\r\na=mid:0\r\na=sctp-port:5000\r\n"
                  "a=max-message-size:262144\r\n");
    EXPECT_TRUE(
        offer("").contains("m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP4 0.0.0.0\r\n"));
    EXPECT_TRUE(
        offer(v6).contains("m=application 5001 UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP6 2001:db8::1"));
    EXPECT_TRUE(offer(v4 + v6 + relay).contains("m=application 5003 "));
}

TEST(NetherNetSignal, CandidateNamesItsCredentials) {
    EXPECT_EQ(
        CandidateWithUfrag("candidate:1 1 udp 9 192.0.2.1 5 typ host generation 0 network-id 1", "abcd"),
        "candidate:1 1 udp 9 192.0.2.1 5 typ host generation 0 ufrag abcd network-id 1");
    EXPECT_EQ(CandidateWithUfrag("candidate:1 1 UDP 9 192.0.2.1 5 typ host", "abcd"),
              "candidate:1 1 UDP 9 192.0.2.1 5 typ host");
}

TEST(NetherNetSignal, ParsesLikeTheReference) {
    std::mt19937 rng(7);
    const char alphabet[] = "ab \r\n=:identity1";
    auto randStr = [&](int n) {
        std::string s;
        for (int i = 0; i < n; i++)
            s.push_back(alphabet[rng() % (sizeof(alphabet) - 1)]);
        return s;
    };

    for (int i = 0; i < 20000; i++) {
        const std::string id = "123";
        std::string text;
        switch (rng() % 6) {
        case 0:
            text = "CONNECTRESPONSE 123 body with spaces";
            break;
        case 1:
            text = "CANDIDATEADD 124 x";
            break;
        case 2:
            text = "CANDIDATEADD 123";
            break;
        case 3:
            text = "NOSPACE";
            break;
        case 4:
            text = "CONNECTERROR 123 ";
            break;
        default:
            text = randStr(int(rng() % 12));
            break;
        }
        std::optional<Signal> ref;
        RefHandler("host", id, (rng() & 1) ? "HoSt" : "other", text, ref);
        SignalInbox inbox("HOST", id);
        const bool fromHost = ref.has_value() || (rng() & 1);
        inbox.Receive(fromHost ? "hOsT" : "nope", text);
        auto got = inbox.Next(std::chrono::milliseconds(0));
        std::optional<Signal> expect;
        if (fromHost)
            RefHandler("host", id, "host", text, expect);
        EXPECT_EQ(got.has_value(), expect.has_value());
        if (got && expect) {
            EXPECT_EQ(got->command, expect->command);
            EXPECT_EQ(got->payload, expect->payload);
        }
    }
}

TEST(NetherNetSignal, ParsesErrors) {
    EXPECT_EQ(ParseSignal("CONNECTERROR 9 12")->payload, "12");
    EXPECT_FALSE(ParseSignal("CONNECTERROR 9"));
    EXPECT_EQ(ParseSignal(SignalText(kCandidateAdd, "9", "a b"))->connection, "9");
    EXPECT_TRUE(ParseSignal("X 9 ")->payload.empty());
}

TEST(NetherNetSignal, InboxWaitsForItsConnection) {
    SignalInbox inbox("h", "5");
    std::thread t([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        inbox.Receive("H", "CANDIDATEADD 5 c1");
        inbox.Receive("h", "CANDIDATEADD 5 c2");
    });
    auto a = inbox.Next(std::chrono::milliseconds(2000));
    ASSERT_TRUE(a);
    EXPECT_EQ(a->payload, "c1");
    auto b = inbox.Next(std::chrono::milliseconds(2000));
    ASSERT_TRUE(b);
    EXPECT_EQ(b->payload, "c2");
    t.join();
    EXPECT_FALSE(inbox.Next(std::chrono::milliseconds(10)));
}

TEST(NetherNetSignal, InboxForwardsQueuedSignalsFirst) {
    SignalInbox inbox("realm", "123");
    inbox.Receive("realm", "CONNECTRESPONSE 123 answer");
    EXPECT_EQ(inbox.Next(std::chrono::milliseconds(0))->payload, "answer");
    // Already queued when ReliableDataChannel opens, plus new trickle ICE.
    inbox.Receive("realm", "CANDIDATEADD 123 queued");
    std::vector<std::string> delivered;
    inbox.Forward([&](Signal signal) {
        delivered.push_back(signal.payload);
        if (signal.payload == "queued")
            inbox.Receive("realm", "CANDIDATEADD 123 reentrant");
    });
    inbox.Receive("realm", "CANDIDATEADD 999 stale");
    inbox.Receive("other", "CANDIDATEADD 123 foreign");
    inbox.Receive("realm", "CANDIDATEADD 123 live");
    EXPECT_EQ(delivered, (std::vector<std::string>{"queued", "reentrant", "live"}));
    EXPECT_FALSE(inbox.Next(std::chrono::milliseconds(0)));
}
