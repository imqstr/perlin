#include "network/nethernet/LanSession.hpp"
#include "network/nethernet/Interfaces.hpp"
#include "network/nethernet/LanWire.hpp"

#ifdef __EMSCRIPTEN__

namespace perlin::lan {
    struct Session::Impl {};
    Session::Session() = default;
    Session::~Session() = default;
    std::shared_ptr<Session> Session::Open(std::string& error) {
        error = "LAN discovery isn't available in the browser";
        return nullptr;
    }
    void Session::Scan() {}
    std::vector<Host> Session::Hosts() const {
        return {};
    }
    std::optional<Host> Session::FindHost(uint64_t) const {
        return std::nullopt;
    }
    bool Session::WaitFor(uint64_t, int) {
        return false;
    }
    bool Session::Send(const std::string&, const std::string&, bool, std::string& error) {
        error = "not available";
        return false;
    }
    void Session::SetHandler(std::function<void(const std::string&, const std::string&)>) {}
    bool Session::Credentials(std::vector<friendworld::IceServerInfo>&, std::string&) {
        return true;
    }
    bool Session::Alive() const {
        return false;
    }
    void Session::Close() {}
}

#else

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <algorithm>
#include <charconv>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <thread>

namespace perlin::lan {

    namespace {
#ifdef _WIN32
        using Socket = SOCKET;
        constexpr Socket kInvalid = INVALID_SOCKET;
        void CloseSocket(Socket s) {
            closesocket(s);
        }
        void EnsureSockets() {
            static const bool once = [] {
                WSADATA data;
                WSAStartup(MAKEWORD(2, 2), &data);
                return true;
            }();
            (void)once;
        }
#else
        using Socket = int;
        constexpr Socket kInvalid = -1;
        void CloseSocket(Socket s) {
            close(s);
        }
        void EnsureSockets() {}
#endif

    }

    struct Session::Impl {
        Socket sock = kInvalid;
        uint64_t networkId = 0;
        std::atomic<bool> stop{false};
        std::thread reader;
        mutable std::mutex mutex;
        std::condition_variable cv;
        struct Peer {
            Host host;
            sockaddr_in address{};
            uint64_t version = 0;
            uint64_t receiveStream = 0;
            std::set<uint64_t> received;
        };
        struct PendingDelivery {
            uint64_t recipient;
            sockaddr_in address;
            bool acknowledged = false;
        };
        std::map<uint64_t, Peer> peers;
        std::map<uint64_t, PendingDelivery> pending;
        uint64_t nextSequence = 0;
        std::function<void(const std::string&, const std::string&)> handler;
        std::vector<sockaddr_in> targets;
        std::mutex sendMutex;

        bool SendTo(const std::vector<uint8_t>& packet, const sockaddr_in& to) {
            std::lock_guard lock(sendMutex);
            if (stop || packet.empty())
                return false;
            return sendto(sock, reinterpret_cast<const char*>(packet.data()), static_cast<int>(packet.size()),
                          0, reinterpret_cast<const sockaddr*>(&to),
                          sizeof(to)) == static_cast<int>(packet.size());
        }

        void Handle(const uint8_t* data, size_t size, const sockaddr_in& from) {
            wire::Packet packet;
            if (!wire::Decode({data, size}, packet) || packet.sender == networkId)
                return;
            if (packet.kind == wire::Response) {
                Host host;
                if (!wire::ParseServerData(packet.advertisement, host))
                    return;
                char ip[INET_ADDRSTRLEN] = {};
                inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
                host.networkId = packet.sender;
                host.ip = ip;
                host.port = ntohs(from.sin_port);
                std::lock_guard lock(mutex);
                Peer& peer = peers[packet.sender];
                peer.host = std::move(host);
                peer.address = from;
                peer.version = packet.version;
                cv.notify_all();
                return;
            }
            if (packet.recipient != networkId)
                return;
            if (packet.kind == wire::Ack) {
                std::lock_guard lock(mutex);
                const auto it = pending.find(packet.sequence);
                if (packet.stream == networkId && it != pending.end() &&
                    it->second.recipient == packet.sender &&
                    it->second.address.sin_addr.s_addr == from.sin_addr.s_addr &&
                    it->second.address.sin_port == from.sin_port) {
                    it->second.acknowledged = true;
                    cv.notify_all();
                }
                return;
            }

            const bool reliable = packet.kind == wire::ReliableMessage;
            std::function<void(const std::string&, const std::string&)> onSignal;
            {
                std::lock_guard lock(mutex);
                const auto it = peers.find(packet.sender);
                if (it == peers.end())
                    return;
                Peer& peer = it->second;
                bool firstDelivery = true;
                if (reliable) {
                    if (peer.receiveStream != packet.stream) {
                        peer.receiveStream = packet.stream;
                        peer.received.clear();
                    }
                    constexpr uint64_t receiveWindow = 256;
                    const uint64_t highest = peer.received.empty() ? 0 : *peer.received.rbegin();
                    if (packet.sequence <= highest && highest - packet.sequence >= receiveWindow)
                        return;
                    firstDelivery = peer.received.insert(packet.sequence).second;
                    const uint64_t latest = std::max(highest, packet.sequence);
                    if (latest >= receiveWindow)
                        peer.received.erase(peer.received.begin(),
                                            peer.received.upper_bound(latest - receiveWindow));
                }
                if (firstDelivery && !packet.text.empty() && packet.text != "Ping")
                    onSignal = handler;
            }
            if (reliable) {
                SendTo(wire::Encode({.kind = wire::Ack,
                                     .sender = networkId,
                                     .version = wire::kReliableVersion,
                                     .recipient = packet.sender,
                                     .stream = packet.stream,
                                     .sequence = packet.sequence}),
                       from);
            }
            if (onSignal)
                onSignal(std::to_string(packet.sender), packet.text);
        }
    };

    Session::Session() : impl(std::make_unique<Impl>()) {}
    Session::~Session() {
        Close();
    }

    std::shared_ptr<Session> Session::Open(std::string& error) {
        EnsureSockets();
        std::shared_ptr<Session> s(new Session());
        Impl& im = *s->impl;
        im.sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (im.sock == kInvalid) {
            error = "cannot open a UDP socket";
            return nullptr;
        }
        int on = 1;
        setsockopt(im.sock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof on);
#ifdef _WIN32
        DWORD timeout = 200;
        setsockopt(im.sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
#else
        timeval tv{0, 200000};
        setsockopt(im.sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
        std::mt19937_64 rng(std::random_device{}());
        im.networkId = rng() | 1;

        sockaddr_in t{};
        t.sin_family = AF_INET;
        t.sin_port = htons(wire::kPort);
        t.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        im.targets.push_back(t);
        t.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        im.targets.push_back(t);
        net::ForEachInterface([&](const net::InterfaceAddress& i) {
            if (!i.address || i.address->sa_family != AF_INET || !i.canBroadcast || !i.up || !i.broadcast)
                return;
            sockaddr_in b = *reinterpret_cast<const sockaddr_in*>(i.broadcast);
            b.sin_port = htons(wire::kPort);
            im.targets.push_back(b);
        });
        Impl* raw = &im;
        im.reader = std::thread([raw] {
            uint8_t buf[wire::kMaxDatagramSize];
            while (!raw->stop) {
                sockaddr_in from{};
#ifdef _WIN32
                int fromLen = sizeof from;
#else
                socklen_t fromLen = sizeof from;
#endif
                const int n = static_cast<int>(recvfrom(raw->sock, reinterpret_cast<char*>(buf), sizeof buf,
                                                        0, reinterpret_cast<sockaddr*>(&from), &fromLen));
                if (n > 0)
                    raw->Handle(buf, static_cast<size_t>(n), from);
            }
        });
        return s;
    }

    void Session::Scan() {
        const std::vector<uint8_t> packet = wire::Encode({.kind = wire::Request, .sender = impl->networkId});
        if (packet.empty())
            return;
        for (const sockaddr_in& t : impl->targets)
            impl->SendTo(packet, t);
    }

    std::vector<Host> Session::Hosts() const {
        std::lock_guard lock(impl->mutex);
        std::vector<Host> out;
        for (const auto& [id, peer] : impl->peers)
            out.push_back(peer.host);
        return out;
    }

    std::optional<Host> Session::FindHost(uint64_t networkId) const {
        std::lock_guard lock(impl->mutex);
        const auto it = impl->peers.find(networkId);
        if (it == impl->peers.end())
            return std::nullopt;
        return it->second.host;
    }

    bool Session::WaitFor(uint64_t networkId, int timeoutMs) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        std::unique_lock lock(impl->mutex);
        while (!impl->peers.contains(networkId)) {
            lock.unlock();
            Scan();
            lock.lock();
            if (impl->cv.wait_for(lock, std::chrono::milliseconds(500), [&] {
                    return impl->peers.contains(networkId);
                }))
                break;
            if (std::chrono::steady_clock::now() > end)
                return false;
        }
        return true;
    }

    bool Session::Send(const std::string& to, const std::string& text, bool waitDelivery,
                       std::string& error) {
        uint64_t id = 0;
        const auto parsed = std::from_chars(to.data(), to.data() + to.size(), id);
        if (parsed.ec != std::errc{} || parsed.ptr != to.data() + to.size() || id == 0) {
            error = "invalid LAN host identifier";
            return false;
        }
        wire::Packet packet{.kind = wire::Message, .sender = impl->networkId, .recipient = id, .text = text};
        sockaddr_in address{};
        {
            std::lock_guard lock(impl->mutex);
            const auto it = impl->peers.find(id);
            if (it == impl->peers.end()) {
                error = "that game is no longer visible on the network";
                return false;
            }
            address = it->second.address;
            packet.version = it->second.version;
            if (waitDelivery && packet.version == wire::kReliableVersion) {
                packet.kind = wire::ReliableMessage;
                packet.stream = impl->networkId;
                packet.sequence = ++impl->nextSequence;
                impl->pending.emplace(packet.sequence, Impl::PendingDelivery{id, address});
            }
        }
        const auto datagram = wire::Encode(packet);
        bool sent = impl->SendTo(datagram, address);
        if (packet.kind != wire::ReliableMessage) {
            if (!sent)
                error = "could not send the LAN signal";
            return sent;
        }

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        std::unique_lock lock(impl->mutex);
        const auto delivery = impl->pending.find(packet.sequence);
        while (sent && !impl->stop && !delivery->second.acknowledged) {
            const auto retryAt =
                std::min(deadline, std::chrono::steady_clock::now() + std::chrono::milliseconds(250));
            if (impl->cv.wait_until(lock, retryAt,
                                    [&] {
                                        return delivery->second.acknowledged || impl->stop;
                                    }) ||
                std::chrono::steady_clock::now() >= deadline)
                break;
            lock.unlock();
            sent = impl->SendTo(datagram, address);
            lock.lock();
        }
        const bool acknowledged = delivery->second.acknowledged;
        impl->pending.erase(delivery);
        if (!acknowledged)
            error = sent ? "the LAN host did not acknowledge the signal" : "could not send the LAN signal";
        return acknowledged;
    }

    void Session::SetHandler(std::function<void(const std::string&, const std::string&)> handler) {
        std::lock_guard lock(impl->mutex);
        impl->handler = std::move(handler);
    }

    bool Session::Credentials(std::vector<friendworld::IceServerInfo>&, std::string&) {
        return true;
    }

    bool Session::Alive() const {
        return impl && !impl->stop;
    }

    void Session::Close() {
        if (!impl || impl->stop.exchange(true))
            return;
        {
            std::lock_guard lock(impl->mutex);
            impl->cv.notify_all();
        }
        if (impl->reader.joinable())
            impl->reader.join();
        std::lock_guard lock(impl->sendMutex);
        if (impl->sock != kInvalid)
            CloseSocket(impl->sock);
        impl->sock = kInvalid;
    }

}

#endif
