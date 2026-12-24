#pragma once
#include <rtc/rtc.hpp>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <regex>
#include <string>
#include <thread>
#include <vector>

namespace perlin::test {
    enum class Side { Offerer, Answerer };
    using Datagram = std::vector<uint8_t>;

    // Route checks (STUN) start with 0 or 1, handshakes and data with 20 or more.
    inline bool IsRouteCheck(const Datagram& datagram) {
        return !datagram.empty() && datagram[0] < 4;
    }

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
        void Send(const Datagram& datagram, uint16_t to) const {
            const sockaddr_in address = Loopback(to);
            sendto(fd, datagram.data(), datagram.size(), 0, reinterpret_cast<const sockaddr*>(&address),
                   sizeof(address));
        }
        static sockaddr_in Loopback(uint16_t port) {
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            address.sin_port = htons(port);
            return address;
        }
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

    // Stands between two peers. The filter sees every datagram and returns the ones to pass on to the other side.
    class PeerLink {
    public:
        using Filter = std::function<std::vector<Datagram>(Side sender, const Datagram&)>;

        explicit PeerLink(Filter filter) : filter(std::move(filter)) {}
        ~PeerLink() {
            stopping = true;
            if (worker.joinable())
                worker.join();
        }

        // Milliseconds from the answer to an open channel, or -1. Adds `answerLine` to the answer.
        int Connect(std::chrono::milliseconds linger = {}, const std::string& answerLine = {}) {
            using namespace std::chrono_literals;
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
            offer = std::string(*offerer.localDescription());
            uint16_t offererPort = 0, answererPort = 0;
            answerer.setRemoteDescription(
                rtc::Description(Reroute(offer, towardOfferer.port, offererPort), "offer"));
            answerer.setLocalDescription(rtc::Description::Type::Answer);
            if (!answerReady.Wait(5s))
                return -1;
            const std::string answer =
                Reroute(std::string(*answerer.localDescription()), towardAnswerer.port, answererPort);
            const size_t media = answer.find("m=application");
            Start(offererPort, answererPort);
            const auto started = std::chrono::steady_clock::now();
            offerer.setRemoteDescription(
                rtc::Description(answer.substr(0, media) + answerLine + answer.substr(media), "answer"));
            const bool opened = open.Wait(10s);
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started);
            std::this_thread::sleep_for(linger);
            channel->resetCallbacks();
            offerer.close();
            answerer.close();
            return opened ? int(elapsed.count()) : -1;
        }

        std::string offer;

    private:
        // Returns the description with its route replaced by `port`, and the real port in `own`.
        static std::string Reroute(const std::string& text, uint16_t port, uint16_t& own) {
            const std::regex candidate(R"((a=candidate:\S+ \d UDP \d+ 127\.0\.0\.1 )(\d+)( typ host))",
                                       std::regex::icase);
            std::smatch match;
            if (std::regex_search(text, match, candidate))
                own = uint16_t(std::stoi(match[2]));
            return std::regex_replace(text, candidate, "$01" + std::to_string(port) + "$03");
        }
        void Start(uint16_t offererPort, uint16_t answererPort) {
            worker = std::thread([this, offererPort, answererPort] {
                pollfd ready[2]{{towardAnswerer.fd, POLLIN, 0}, {towardOfferer.fd, POLLIN, 0}};
                while (!stopping) {
                    if (poll(ready, 2, 20) <= 0)
                        continue;
                    if (ready[0].revents & POLLIN)
                        Forward(towardAnswerer, towardOfferer, answererPort, Side::Offerer);
                    if (ready[1].revents & POLLIN)
                        Forward(towardOfferer, towardAnswerer, offererPort, Side::Answerer);
                }
            });
        }
        void Forward(const Socket& from, const Socket& through, uint16_t to, Side sender) const {
            Datagram datagram(2048);
            const ssize_t size = recv(from.fd, datagram.data(), datagram.size(), 0);
            if (size <= 0)
                return;
            datagram.resize(size_t(size));
            for (const auto& passed : filter(sender, datagram))
                through.Send(passed, to);
        }

        const Filter filter;
        Socket towardAnswerer, towardOfferer;
        std::atomic<bool> stopping{false};
        std::thread worker;
    };
}
