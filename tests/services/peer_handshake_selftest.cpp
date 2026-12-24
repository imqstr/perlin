#include "network/nethernet/PeerChannel.hpp"

#include <gtest/gtest.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <regex>
#include <string>
#include <thread>

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {
    enum class Side { None, Offerer, Answerer };

    struct Socket {
        int fd = -1;
        uint16_t port = 0;
        Socket() {
            fd = socket(AF_INET, SOCK_DGRAM, 0);
            sockaddr_in address = Loopback(0);
            socklen_t size = sizeof(address);
            if (bind(fd, reinterpret_cast<sockaddr*>(&address), size) == 0 &&
                getsockname(fd, reinterpret_cast<sockaddr*>(&address), &size) == 0)
                port = ntohs(address.sin_port);
        }
        ~Socket() {
            close(fd);
        }
        Socket(const Socket&) = delete;
        Socket& operator=(const Socket&) = delete;
        static sockaddr_in Loopback(uint16_t port) {
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            address.sin_port = htons(port);
            return address;
        }
    };

    // Stands between two peers and loses one datagram of the handshake. Route checks always pass.
    class LossyLink {
    public:
        LossyLink(Side loser, int lostIndex) : loser(loser), lostIndex(lostIndex) {}
        ~LossyLink() {
            stopping = true;
            if (worker.joinable())
                worker.join();
        }
        void Start(uint16_t offererPort, uint16_t answererPort) {
            worker = std::thread([this, offererPort, answererPort] {
                pollfd ready[2]{{towardAnswerer.fd, POLLIN, 0}, {towardOfferer.fd, POLLIN, 0}};
                while (!stopping) {
                    if (poll(ready, 2, 20) <= 0)
                        continue;
                    if (ready[0].revents & POLLIN)
                        Forward(towardAnswerer, towardOfferer, answererPort, Side::Offerer, sentByOfferer);
                    if (ready[1].revents & POLLIN)
                        Forward(towardOfferer, towardAnswerer, offererPort, Side::Answerer, sentByAnswerer);
                }
            });
        }
        Socket towardAnswerer, towardOfferer;
        std::atomic<bool> lost{false};

    private:
        void Forward(const Socket& from, const Socket& through, uint16_t port, Side sender, int& sent) {
            unsigned char data[2048];
            const ssize_t size = recv(from.fd, data, sizeof(data), 0);
            if (size <= 0)
                return;
            const bool routeCheck = data[0] < 4;
            if (!routeCheck && sender == loser && sent++ == lostIndex) {
                lost = true;
                return;
            }
            const sockaddr_in to = Socket::Loopback(port);
            sendto(through.fd, data, size_t(size), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
        }
        const Side loser;
        const int lostIndex;
        int sentByOfferer = 0, sentByAnswerer = 0;
        std::atomic<bool> stopping{false};
        std::thread worker;
    };

    struct Event {
        void Set() {
            {
                std::lock_guard lock(mutex);
                set = true;
            }
            changed.notify_all();
        }
        bool Wait(std::chrono::milliseconds limit) {
            std::unique_lock lock(mutex);
            return changed.wait_for(lock, limit, [&] {
                return set;
            });
        }
        std::mutex mutex;
        std::condition_variable changed;
        bool set = false;
    };

    // Returns the description with its route replaced by `port`, and the real port in `own`.
    std::string Reroute(const rtc::Description& description, uint16_t port, uint16_t& own) {
        const std::string text = std::string(description);
        const std::regex candidate(R"((a=candidate:\S+ \d UDP \d+ 127\.0\.0\.1 )(\d+)( typ host))",
                                   std::regex::icase);
        std::smatch match;
        if (std::regex_search(text, match, candidate))
            own = uint16_t(std::stoi(match[2]));
        return std::regex_replace(text, candidate, "$01" + std::to_string(port) + "$03");
    }

    // Milliseconds from the answer to an open channel, or -1.
    int Connect(Side loser, int lostIndex, bool& lost) {
        LossyLink link(loser, lostIndex);
        rtc::Configuration config;
        config.bindAddress = "127.0.0.1";
        config.disableAutoNegotiation = true;
        Event offerReady, answerReady, open;
        rtc::PeerConnection offerer(config), answerer(config);
        offerer.onGatheringStateChange([&](rtc::PeerConnection::GatheringState state) {
            if (state == rtc::PeerConnection::GatheringState::Complete)
                offerReady.Set();
        });
        answerer.onGatheringStateChange([&](rtc::PeerConnection::GatheringState state) {
            if (state == rtc::PeerConnection::GatheringState::Complete)
                answerReady.Set();
        });
        const auto channel = offerer.createDataChannel("ReliableDataChannel");
        channel->onOpen([&] {
            open.Set();
        });
        offerer.setLocalDescription();
        if (!offerReady.Wait(5s))
            return -1;
        uint16_t offererPort = 0, answererPort = 0;
        answerer.setRemoteDescription(rtc::Description(
            Reroute(*offerer.localDescription(), link.towardOfferer.port, offererPort), "offer"));
        answerer.setLocalDescription(rtc::Description::Type::Answer);
        if (!answerReady.Wait(5s))
            return -1;
        const std::string answer =
            Reroute(*answerer.localDescription(), link.towardAnswerer.port, answererPort);
        link.Start(offererPort, answererPort);
        const auto started = Clock::now();
        offerer.setRemoteDescription(rtc::Description(answer, "answer"));
        const bool opened = open.Wait(10s);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started);
        lost = link.lost;
        channel->resetCallbacks();
        offerer.close();
        answerer.close();
        return opened ? int(elapsed.count()) : -1;
    }
}

std::string CaseName(const testing::TestParamInfo<std::tuple<Side, int>>& info) {
    const auto [loser, index] = info.param;
    return (loser == Side::Offerer ? "Offerer" : "Answerer") + std::to_string(index);
}

class PeerHandshake : public testing::TestWithParam<std::tuple<Side, int>> {};

INSTANTIATE_TEST_SUITE_P(LostDatagram, PeerHandshake,
                         testing::Combine(testing::Values(Side::Offerer, Side::Answerer),
                                          testing::Range(0, 8)),
                         CaseName);

TEST_P(PeerHandshake, OpensWithinASecond) {
    rtc::SetSctpSettings(perlin::nethernet::PeerSctpSettings());
    const auto [loser, index] = GetParam();
    bool lost = false;
    const int elapsed = Connect(loser, index, lost);
    EXPECT_GE(elapsed, 0) << (lost ? "lost" : "not sent");
    EXPECT_LT(elapsed, 900);
}
