#include "network/nethernet/NetherNet.hpp"
#include "util/DeviceOs.hpp"

#include <gtest/gtest.h>
#include <httplib.h>
#include <rtc/rtc.hpp>

#include <chrono>
#include <mutex>
#include <regex>
#include <semaphore>
#include <string>
#include <thread>
#include <vector>

using namespace perlin;

namespace {
    using Lines = std::vector<std::string>;

    struct Seen {
        std::string target, version, body;
        Lines fields;
    };

    // Answers offers with a second peer, like a server does, and keeps what arrived.
    class Host {
    public:
        explicit Host(std::string answerRole = {}) : role(std::move(answerRole)) {
            // Ends a TLS greeting quickly.
            server.set_read_timeout(1);
            server.set_keep_alive_timeout(1);
            server.Get("/v1/join", [this](const httplib::Request& request, httplib::Response& response) {
                Keep(request);
                response.set_content(status, "application/json");
            });
            server.Post(R"(/v1/join/(\d+))",
                        [this](const httplib::Request& request, httplib::Response& response) {
                            Keep(request);
                            response.set_content(Answer(request.body), "application/sdp");
                        });
            port = uint16_t(server.bind_to_any_port("127.0.0.1"));
            thread = std::thread([this] {
                server.listen_after_bind();
            });
            server.wait_until_ready();
        }
        ~Host() {
            server.stop();
            thread.join();
            peers.clear();
        }
        std::vector<Seen> Requests() {
            std::lock_guard lock(mutex);
            return seen;
        }
        SignalingRoute Route() const {
            return {port, 0, false, false};
        }
        std::string status = R"({"name":"Test","protocol":)" + std::to_string(kBedrockProtocol) +
                             R"(,"version":")" + kBedrockVersion + "\"}";
        uint16_t port = 0;

    private:
        void Keep(const httplib::Request& request) {
            Seen entry{request.target, request.version, request.body, {}};
            for (const auto& [name, value] : request.headers)
                entry.fields.push_back(name + ": " + value);
            std::lock_guard lock(mutex);
            seen.push_back(std::move(entry));
        }
        std::string Answer(const std::string& offer) {
            auto peer = std::make_shared<rtc::PeerConnection>(rtc::Configuration{});
            std::binary_semaphore gathered(0);
            peer->onGatheringStateChange([&](rtc::PeerConnection::GatheringState state) {
                if (state == rtc::PeerConnection::GatheringState::Complete)
                    gathered.release();
            });
            peer->setRemoteDescription(rtc::Description(offer, rtc::Description::Type::Offer));
            (void)gathered.try_acquire_for(std::chrono::seconds(5));
            peer->onGatheringStateChange(nullptr);
            peers.push_back(peer);
            const std::string text = std::string(*peer->localDescription());
            return role.empty() ? text : std::regex_replace(text, std::regex("a=setup:\\w+"), role);
        }

        std::string role;
        httplib::Server server;
        std::thread thread;
        std::mutex mutex;
        std::vector<Seen> seen;
        std::vector<std::shared_ptr<rtc::PeerConnection>> peers;
    };

    const ClientIdentity& Player() {
        static ClientIdentity identity;
        static const std::string token =
            identity.BuildMultiplayerToken("Alice", "0934d99e-b8e9-3383-85f0-f9964f084261");
        return identity;
    }

    bool Join(NetherNet& client, SignalingRoute route) {
        return client.Connect(
            "127.0.0.1", route,
            [] {
                return &Player();
            },
            5);
    }

    Lines Split(const std::string& text) {
        Lines lines;
        size_t from = 0;
        for (size_t end = 0; (end = text.find("\r\n", from)) != std::string::npos; from = end + 2)
            lines.push_back(text.substr(from, end - from));
        EXPECT_EQ(from, text.size()) << "every line ends with CR LF";
        return lines;
    }

    std::string Query() {
        return "/v1/join?version=" + std::string(kBedrockVersion) +
               "&protocol=" + std::to_string(kBedrockProtocol) +
               "&platform=" + std::to_string(static_cast<int>(CurrentDeviceOs())) +
               "&id=" + std::to_string(nethernet::NetworkId());
    }
}

TEST(JoinWire, SendsOneProbeAndOneOffer) {
    Host host;
    NetherNet client;
    ASSERT_TRUE(Join(client, host.Route())) << client.LastError();
    const auto requests = host.Requests();
    ASSERT_EQ(requests.size(), 2u);
    const std::string authority = "127.0.0.1:" + std::to_string(host.port);

    EXPECT_EQ(requests[0].target, Query());
    EXPECT_EQ(requests[0].version, "HTTP/1.1");
    EXPECT_EQ(requests[0].fields,
              (Lines{"User-Agent: libhttpclient/1.0.0.0", "Host: " + authority, "Connection: Keep-Alive"}));
    EXPECT_EQ(requests[1].target, "/v1/join/" + std::to_string(nethernet::NetworkId()));
    EXPECT_EQ(
        requests[1].fields,
        (Lines{"content-type: application/sdp", "User-Agent: libhttpclient/1.0.0.0", "Host: " + authority,
               "Content-Length: " + std::to_string(requests[1].body.size()), "Connection: Keep-Alive"}));
}

TEST(JoinWire, OfferReadsLikeTheGame) {
    Host host;
    NetherNet client;
    ASSERT_TRUE(Join(client, host.Route())) << client.LastError();
    Lines lines = Split(host.Requests().back().body);

    Lines candidates;
    std::erase_if(lines, [&](const std::string& line) {
        if (!line.starts_with("a=candidate:"))
            return false;
        candidates.push_back(line);
        return true;
    });
    ASSERT_FALSE(candidates.empty());
    for (const auto& candidate : candidates)
        EXPECT_NE(candidate.find(" typ host"), std::string::npos) << candidate;

    const Lines expected{"v=0",
                         "o=- \\d{1,19} 2 IN IP4 127\\.0\\.0\\.1",
                         "s=-",
                         "t=0 0",
                         "a=group:BUNDLE 0",
                         "a=extmap-allow-mixed",
                         "a=msid-semantic: WMS",
                         "a=identity:[A-Za-z0-9+/]+=*",
                         "m=application \\d+ UDP/DTLS/SCTP webrtc-datachannel",
                         "c=IN IP[46] [0-9a-f.:]+",
                         "a=ice-ufrag:[A-Za-z0-9+/]+",
                         "a=ice-pwd:[A-Za-z0-9+/]+",
                         "a=ice-options:trickle",
                         "a=fingerprint:sha-256 ([0-9A-F]{2}:){31}[0-9A-F]{2}",
                         "a=setup:actpass",
                         "a=mid:0",
                         "a=sctp-port:5000",
                         "a=max-message-size:262144"};
    ASSERT_EQ(lines.size(), expected.size());
    for (size_t i = 0; i < lines.size(); ++i)
        EXPECT_TRUE(std::regex_match(lines[i], std::regex(expected[i]))) << lines[i].substr(0, 200);
    EXPECT_LE(std::stoull(lines[1].substr(4)), uint64_t(INT64_MAX));
}

TEST(JoinWire, KnownServerGetsOnlyTheOffer) {
    Host host;
    const SignalingRoute asked{host.port, 0, true, true};
    NetherNetServerInfo info;
    info.protocol = kBedrockProtocol;
    info.version = kBedrockVersion;
    nethernet::RememberServer("127.0.0.1", asked, {host.Route(), info});
    NetherNet client;
    ASSERT_TRUE(Join(client, asked)) << client.LastError();
    ASSERT_EQ(host.Requests().size(), 1u);
    EXPECT_TRUE(host.Requests()[0].target.starts_with("/v1/join/"));
}

TEST(JoinWire, KnownServerThatMovedIsAskedAgain) {
    Host host;
    const SignalingRoute asked{host.port, 0, true, true};
    NetherNetServerInfo info;
    info.protocol = kBedrockProtocol;
    info.version = kBedrockVersion;
    nethernet::RememberServer("127.0.0.1", asked, {{host.port, 0, true, false}, info});
    NetherNet client;
    ASSERT_TRUE(Join(client, asked)) << client.LastError();
    ASSERT_EQ(host.Requests().size(), 2u);
    EXPECT_EQ(host.Requests()[0].target, Query());
    const auto known = nethernet::FindKnownServer("127.0.0.1", asked);
    ASSERT_TRUE(known);
    EXPECT_FALSE(known->route.https);
}

TEST(JoinWire, OlderServerIsAskedWithItsVersion) {
    Host host;
    host.status = R"({"name":"Old","protocol":)" + std::to_string(kPreviousBedrockProtocol) +
                  R"(,"version":")" + kPreviousBedrockVersion + "\"}";
    NetherNet client;
    ASSERT_TRUE(Join(client, host.Route())) << client.LastError();
    ASSERT_EQ(host.Requests().size(), 3u);
    EXPECT_EQ(host.Requests()[0].target, Query());
    EXPECT_TRUE(host.Requests()[1].target.starts_with(
        "/v1/join?version=" + std::string(kPreviousBedrockVersion) + "&"));
}

TEST(JoinWire, AnySuccessIsEnoughToJoin) {
    Host host;
    host.status = "<html>";
    NetherNet client;
    EXPECT_TRUE(Join(client, host.Route())) << client.LastError();
    NetherNetServerInfo info;
    std::string error;
    EXPECT_FALSE(NetherNet::Ping("127.0.0.1", host.Route(), info, error, 2));
}

TEST(JoinWire, RefusesAnAnswerWithoutARole) {
    Host host("a=setup:actpass");
    NetherNet client;
    EXPECT_FALSE(Join(client, host.Route()));
}

TEST(JoinWire, PingNamesTheClient) {
    Host host;
    NetherNetServerInfo info;
    std::string error;
    ASSERT_TRUE(NetherNet::Ping("127.0.0.1", host.Route(), info, error, 2)) << error;
    EXPECT_EQ(info.name, "Test");
    ASSERT_EQ(host.Requests().size(), 1u);
    EXPECT_EQ(host.Requests()[0].target, Query());
}
