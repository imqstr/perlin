#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace perlin::lan {
    // A datagram is the HMAC-SHA256 of its payload, then the payload in AES-256-ECB.
    namespace wire {
        constexpr uint16_t kPort = 7551;
        constexpr size_t kMaxDatagramSize = 65507;
        constexpr uint64_t kReliableVersion = 1;
        enum Kind : uint16_t { Request = 0, Response = 1, Message = 2, ReliableMessage = 3, Ack = 4 };

        struct Packet {
            Kind kind = Request;
            uint64_t sender = 0;
            uint64_t version = 0;
            uint64_t recipient = 0;
            uint64_t stream = 0;
            uint64_t sequence = 0;
            std::string text;
            std::vector<uint8_t> advertisement;
        };

        std::vector<uint8_t> Encode(const Packet& packet);
        bool Decode(std::span<const uint8_t> datagram, Packet& packet);

        // What a host says about its world in the advertisement of a response.
        struct ServerData {
            std::string name;
            std::string version;
            std::string level;
            std::string nonce;
            int protocol = 0;
            int players = 0, maxPlayers = 0;
            int gameType = 0;
            bool editor = false;
            bool hardcore = false;
            bool onlineAuth = false;
            bool selfSignedAuth = false;
        };
        std::vector<uint8_t> EncodeServerData(const ServerData& data);
        bool ParseServerData(std::span<const uint8_t> body, ServerData& data);
    }
}
