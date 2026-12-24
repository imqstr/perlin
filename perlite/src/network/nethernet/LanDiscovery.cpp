#include "network/nethernet/LanDiscovery.hpp"

#include "util/Log.hpp"
#include "util/ThreadName.hpp"

#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
#define PERLITE_CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
#define PERLITE_CLOSE_SOCKET ::close
#endif

namespace perlin::server {
    namespace {
        SocketHandle Sock(intptr_t s) {
            return static_cast<SocketHandle>(s);
        }
        bool Valid(intptr_t s) {
#ifdef _WIN32
            return Sock(s) != INVALID_SOCKET;
#else
            return s >= 0;
#endif
        }
        std::string Text(const std::string& raw) {
            if (raw.size() < sizeof(sockaddr_in))
                return "?";
            sockaddr_in a{};
            std::memcpy(&a, raw.data(), sizeof(a));
            char host[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &a.sin_addr, host, sizeof(host));
            return std::string(host) + ":" + std::to_string(ntohs(a.sin_port));
        }
    }

    LanDiscovery::~LanDiscovery() {
        Stop();
    }

    bool LanDiscovery::Start(uint16_t p, uint64_t id, Callbacks cb, std::string& error) {
#ifdef _WIN32
        static const bool started = [] {
            WSADATA data;
            return WSAStartup(MAKEWORD(2, 2), &data) == 0;
        }();
        (void)started;
#endif
        port = p;
        networkId = id;
        callbacks = std::move(cb);
        const SocketHandle s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (!Valid(static_cast<intptr_t>(s))) {
            error = "lan discovery: cannot open a udp socket";
            return false;
        }
        int yes = 1;
        // Shared with a Minecraft client on the same machine, which binds 7551 too.
        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
#ifdef SO_REUSEPORT
        ::setsockopt(s, SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char*>(&yes), sizeof(yes));
#endif
        ::setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(INADDR_ANY); // broadcasts only reach a wildcard bind
        if (::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
            PERLITE_CLOSE_SOCKET(s);
            error = "lan discovery: cannot listen on udp " + std::to_string(port) + " (port in use?)";
            return false;
        }
        sock = static_cast<intptr_t>(s);
        // Everything we send goes out of a second socket on a port of its own, so the game's replies
        // (sent back to where our response came from) reach us even when a game on this machine
        // shares port 7551 with the listening socket.
        const SocketHandle r = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (Valid(static_cast<intptr_t>(r))) {
            ::setsockopt(r, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
            sockaddr_in any{};
            any.sin_family = AF_INET;
            any.sin_port = 0;
            any.sin_addr.s_addr = htonl(INADDR_ANY);
            if (::bind(r, reinterpret_cast<sockaddr*>(&any), sizeof(any)) == 0)
                replySock = static_cast<intptr_t>(r);
            else
                PERLITE_CLOSE_SOCKET(r);
        }
        running = true;
        thread = std::thread([this] {
            NameThisThread("LAN");
            Loop();
        });
        return true;
    }

    void LanDiscovery::Stop() {
        if (!running.exchange(false))
            return;
        if (thread.joinable())
            thread.join();
        if (Valid(sock))
            PERLITE_CLOSE_SOCKET(Sock(sock));
        sock = -1;
        if (Valid(replySock))
            PERLITE_CLOSE_SOCKET(Sock(replySock));
        replySock = -1;
    }

    void LanDiscovery::Loop() {
        std::vector<uint8_t> buf(65536);
        while (running) {
            const intptr_t socks[2] = {sock, replySock};
            const int count = Valid(replySock) ? 2 : 1;
#ifdef _WIN32
            WSAPOLLFD pfd[2]{};
            for (int i = 0; i < count; i++) {
                pfd[i].fd = Sock(socks[i]);
                pfd[i].events = POLLRDNORM;
            }
            if (WSAPoll(pfd, static_cast<ULONG>(count), 250) <= 0)
                continue;
#else
            pollfd pfd[2]{};
            for (int i = 0; i < count; i++) {
                pfd[i].fd = Sock(socks[i]);
                pfd[i].events = POLLIN;
            }
            if (::poll(pfd, static_cast<nfds_t>(count), 250) <= 0)
                continue;
#endif
            for (int i = 0; i < count; i++) {
                if (!(pfd[i].revents & (POLLIN | POLLRDNORM)))
                    continue;
                sockaddr_in from{};
                socklen_t len = sizeof(from);
                const int n = static_cast<int>(::recvfrom(Sock(socks[i]), reinterpret_cast<char*>(buf.data()),
                                                          static_cast<int>(buf.size()), 0,
                                                          reinterpret_cast<sockaddr*>(&from), &len));
                if (n <= 0)
                    continue;
                try {
                    Handle(std::span<const uint8_t>(buf).first(static_cast<size_t>(n)),
                           std::string(reinterpret_cast<const char*>(&from), sizeof(from)));
                } catch (const std::exception& e) {
                    LogWarn("perlite", "lan discovery: {}", e.what());
                }
            }
        }
    }

    void LanDiscovery::Handle(std::span<const uint8_t> datagram, const std::string& fromRaw) {
        lan::wire::Packet packet;
        if (!lan::wire::Decode(datagram, packet))
            return;
        if (packet.sender == networkId) {
            // A game on this machine shares port 7551 with us, and the system handed our own unicast
            // message to our socket instead of the game's. Send it again as a broadcast, which every
            // socket on the port gets (other games ignore it: messages name their recipient). The
            // broadcast copy comes back here too and is dropped.
            if (packet.kind != lan::wire::Message)
                return;
            std::vector<uint8_t> copy(datagram.begin(), datagram.end());
            std::lock_guard lock(mutex);
            if (const auto it = rebroadcast.find(copy); it != rebroadcast.end()) {
                rebroadcast.erase(it);
                return;
            }
            if (rebroadcast.size() > 256)
                rebroadcast.clear();
            rebroadcast.insert(std::move(copy));
            Broadcast(datagram);
            return;
        }
        if (packet.kind != lan::wire::Request) {
            std::lock_guard lock(mutex);
            const auto now = std::chrono::steady_clock::now();
            std::erase_if(addresses, [&](const auto& e) {
                return now - e.second.seen > std::chrono::minutes(1);
            });
            addresses[packet.sender] = {fromRaw, now};
        }
        if (packet.kind == lan::wire::Request) {
            const auto reply =
                lan::wire::Encode({.kind = lan::wire::Response,
                                   .sender = networkId,
                                   .advertisement = lan::wire::EncodeServerData(callbacks.serverData())});
            SendTo(reply, fromRaw);
            // A client on this machine shares port 7551 with us, so a unicast reply can land on our
            // own socket; the broadcast copy reaches every socket bound to the port.
            Broadcast(reply);
            return;
        }
        if (packet.kind == lan::wire::Message && packet.recipient == networkId && !packet.text.empty() &&
            packet.text != "Ping")
            callbacks.signal(packet.sender, Text(fromRaw), packet.text);
    }

    bool LanDiscovery::Signal(uint64_t recipient, const std::string& text) {
        std::string to;
        {
            std::lock_guard lock(mutex);
            const auto it = addresses.find(recipient);
            if (it == addresses.end())
                return false;
            to = it->second.raw;
        }
        const auto datagram = lan::wire::Encode(
            {.kind = lan::wire::Message, .sender = networkId, .recipient = recipient, .text = text});
        if (datagram.empty())
            return false;
        SendTo(datagram, to);
        return true;
    }

    void LanDiscovery::SendTo(std::span<const uint8_t> datagram, const std::string& toRaw) {
        const intptr_t out = Valid(replySock) ? replySock : sock;
        if (!Valid(out) || datagram.empty())
            return;
        ::sendto(Sock(out), reinterpret_cast<const char*>(datagram.data()), static_cast<int>(datagram.size()),
                 0, reinterpret_cast<const sockaddr*>(toRaw.data()), static_cast<socklen_t>(toRaw.size()));
    }

    void LanDiscovery::Broadcast(std::span<const uint8_t> datagram) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        SendTo(datagram, std::string(reinterpret_cast<const char*>(&a), sizeof(a)));
    }
}
