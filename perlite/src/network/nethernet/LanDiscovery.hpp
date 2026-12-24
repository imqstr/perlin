#pragma once
#include "network/nethernet/LanWire.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace perlin::server {

    // Hosting side of NetherNet LAN discovery, the way Bedrock 26.60+ clients find worlds under
    // Friends > LAN Games. Clients broadcast a request every two seconds and hosts answer. When a
    // player picks the world, the client signals the WebRTC offer and candidates on the same port.
    class LanDiscovery {
    public:
        struct Callbacks {
            std::function<lan::wire::ServerData()> serverData;
            // A signal ("TYPE CONNECTIONID DATA") addressed to this server.
            std::function<void(uint64_t sender, const std::string& address, const std::string& signal)>
                signal;
        };

        ~LanDiscovery();

        bool Start(uint16_t port, uint64_t networkId, Callbacks callbacks, std::string& error);
        void Stop();
        bool Running() const {
            return running;
        }
        uint64_t NetworkId() const {
            return networkId;
        }

        // Sends a signal to the peer that last messaged us with that network id.
        bool Signal(uint64_t recipient, const std::string& text);

    private:
        struct PeerAddress {
            std::string raw;
            std::chrono::steady_clock::time_point seen;
        };

        void Loop();
        void Handle(std::span<const uint8_t> datagram, const std::string& fromRaw);
        void SendTo(std::span<const uint8_t> datagram, const std::string& toRaw);
        void Broadcast(std::span<const uint8_t> datagram);

        intptr_t sock = -1;
        intptr_t replySock = -1;
        uint16_t port = lan::wire::kPort;
        uint64_t networkId = 0;
        Callbacks callbacks;
        std::atomic<bool> running{false};
        std::thread thread;
        std::mutex mutex;
        std::unordered_map<uint64_t, PeerAddress> addresses;
        std::set<std::vector<uint8_t>> rebroadcast;
    };
}
