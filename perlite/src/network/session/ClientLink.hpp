#pragma once
#include "network/Connection.hpp"
#include "network/bedrock/BatchCodec.hpp"
#include "network/bedrock/PacketCipher.hpp"
#include "protocol/Packets.hpp"
#include "util/Log.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace perlin::server {
    struct ServerConfig;

    // The connection of one client: packets in and out, their batches, compression and encryption.
    class ClientLink {
    public:
        enum class State : uint8_t {
            AwaitSettings,
            AwaitLogin,
            AwaitHandshake,
            ResourcePacks,
            ResourceStack,
            Loading,
            InGame,
            Closing,
            Closed
        };
        // A packet encoded once and queued for many players.
        struct Encoded {
            uint32_t id = 0;
            std::vector<uint8_t> body;
        };

        virtual ~ClientLink() = default;
        ClientLink(const ClientLink&) = delete;
        ClientLink& operator=(const ClientLink&) = delete;

        // Packets the encoder refused (a field that does not match the protocol). Tests assert 0.
        static std::atomic<int>& MalformedSends() {
            static std::atomic<int> count{0};
            return count;
        }

        void OnMessage(std::span<const uint8_t> wire);
        void OnPacket(uint32_t id, std::span<const uint8_t> body);

        template <class P> void Send(const P& packet) {
            std::vector<uint8_t> body;
            if (!net::EncodeChecked(packet, body)) {
                LogWarn("perlite", "refusing to send malformed {}", P::kName);
                MalformedSends()++;
                return;
            }
            Queue(P::kId, std::move(body));
        }
        void SendEncoded(const Encoded& packet) {
            if (!packet.body.empty())
                Queue(packet.id, packet.body);
        }
        void Kick(const std::string& reason);
        virtual void Close() = 0;

        // Also the id of the player's entity.
        uint64_t Id() const {
            return runtimeId;
        }
        const std::string& Name() const {
            return name;
        }
        const std::string& Xuid() const {
            return xuid;
        }
        // The name, or the address of a client that has none yet.
        std::string Label() const {
            return name.empty() ? connection->Describe() : name;
        }
        State GetState() const {
            return state;
        }
        bool InGame() const {
            return state == State::InGame;
        }
        bool IsClosed() const {
            return state == State::Closed;
        }
        // Why the player went: "Disconnected", "Timed out", or a kick message.
        const std::string& LeaveReason() const {
            return leaveReason;
        }
        const Connection& Conn() const {
            return *connection;
        }
        const std::string& Address() const {
            return address;
        }
        std::string RemoteAddress() const {
            return connection->RemoteIp();
        }

    protected:
        using Clock = std::chrono::steady_clock;

        ClientLink(const ServerConfig& config, std::shared_ptr<Connection> connection, uint64_t runtimeId);

        virtual void Handle(uint32_t id, std::span<const uint8_t> body) = 0;
        void Queue(uint32_t id, const std::vector<uint8_t>& body);
        void Queue(uint32_t id, std::vector<uint8_t>&& body);
        void Flush();
        void SendImmediate(uint32_t id, const std::vector<uint8_t>& body);

        std::shared_ptr<Connection> connection;
        BatchCodec codec;
        PacketCipher cipher;
        std::string clientKey;
        State state = State::AwaitSettings;
        const uint64_t runtimeId;
        std::string name, xuid;
        std::string leaveReason = "Disconnected";
        Clock::time_point lastPacket = Clock::now();

    private:
        static constexpr int kPacketsPerSecond = 1500;

        bool MayQueue(uint32_t id, size_t size) const;
        void Take(uint32_t id, std::span<const uint8_t> body);
        // True once the client has sent too much for three seconds.
        bool Floods();

        const ServerConfig& config;
        std::string address;
        std::vector<uint8_t> outgoing;
        std::vector<Packet> packets; // for a client that takes whole packets
        Clock::time_point rateWindow = Clock::now();
        int rateCount = 0;
        int rateStrikes = 0;
    };
}
