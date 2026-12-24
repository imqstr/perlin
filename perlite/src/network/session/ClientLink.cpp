#include "network/session/ClientLink.hpp"

#include "server/Config.hpp"
#include "util/Strings.hpp"

namespace perlin::server {
    ClientLink::ClientLink(const ServerConfig& config, std::shared_ptr<Connection> connection,
                           uint64_t runtimeId)
        : connection(std::move(connection)), runtimeId(runtimeId), config(config),
          address(this->connection->Describe()) {}

    bool ClientLink::MayQueue(uint32_t id, size_t size) const {
        if (state == State::Closed)
            return false;
        if (config.debugLogPackets && state != State::InGame)
            Log("perlite", "{} <- packet {} ({} bytes)", name, id, size);
        return true;
    }

    void ClientLink::Queue(uint32_t id, const std::vector<uint8_t>& body) {
        if (connection->CarriesPackets())
            Queue(id, std::vector<uint8_t>(body));
        else if (MayQueue(id, body.size()))
            BatchCodec::AppendPacket(outgoing, id, body);
    }

    void ClientLink::Queue(uint32_t id, std::vector<uint8_t>&& body) {
        if (!connection->CarriesPackets())
            Queue(id, std::as_const(body));
        else if (MayQueue(id, body.size()))
            packets.push_back({id, std::move(body)});
    }

    void ClientLink::Flush() {
        if (state == State::Closed)
            return;
        if (!packets.empty() && !connection->SendPackets(packets))
            Close();
        if (outgoing.empty())
            return;
        std::vector<uint8_t> wire = codec.SealQuickly(outgoing);
        outgoing.clear();
        if (cipher.Active())
            wire = cipher.Encrypt(wire);
        if (!connection->Send(wire.data(), wire.size(), true))
            Close();
    }

    void ClientLink::SendImmediate(uint32_t id, const std::vector<uint8_t>& body) {
        if (connection->CarriesPackets()) {
            Queue(id, body);
            Flush();
            return;
        }
        std::vector<uint8_t> content;
        BatchCodec::AppendPacket(content, id, body);
        std::vector<uint8_t> wire = codec.SealQuickly(content);
        if (cipher.Active())
            wire = cipher.Encrypt(wire);
        connection->Send(wire.data(), wire.size(), true);
    }

    void ClientLink::Kick(const std::string& reason) {
        if (state == State::Closed)
            return;
        if (leaveReason == "Disconnected")
            leaveReason = str::StripFormatting(reason);
        proto::DisconnectPacket p;
        p.reason = proto::DisconnectFailReason::Unknown;
        p.message = reason;
        p.filteredMessage = reason;
        Send(p);
        Flush();
        Close();
    }

    bool ClientLink::Floods() {
        if (!config.packetRateLimiter || connection->Local())
            return false;
        const auto now = Clock::now();
        if (now - rateWindow >= std::chrono::seconds(1)) {
            rateStrikes = rateCount > kPacketsPerSecond ? rateStrikes + 1 : 0;
            rateWindow = now;
            rateCount = 0;
        }
        return rateStrikes >= 3;
    }

    void ClientLink::OnMessage(std::span<const uint8_t> received) {
        if (state == State::Closed)
            return;
        lastPacket = Clock::now();
        std::vector<uint8_t> batch(received.begin(), received.end());
        const auto offset = codec.Open(batch, &cipher);
        if (!offset) {
            LogWarn("perlite", "{}: {}, closing", connection->Describe(), offset.error());
            Close();
            return;
        }
        if (Floods()) {
            LogWarn("perlite", "{} sent too many packets, disconnecting", Label());
            Kick("disconnectionScreen.badPacket");
            return;
        }
        const auto content = std::span<const uint8_t>(batch).subspan(*offset);
        const bool whole = BatchCodec::Split(content, [this](uint32_t id, std::span<const uint8_t> body) {
            rateCount++;
            if (state != State::Closed)
                Take(id, body);
        });
        if (!whole) {
            LogWarn("perlite", "{}: truncated batch, closing", connection->Describe());
            Close();
        }
    }

    void ClientLink::OnPacket(uint32_t id, std::span<const uint8_t> body) {
        if (state == State::Closed)
            return;
        lastPacket = Clock::now();
        Take(id, body);
    }

    void ClientLink::Take(uint32_t id, std::span<const uint8_t> body) {
        if (config.debugLogPackets && state != State::InGame)
            Log("perlite", "{} -> packet {} ({} bytes)", Label(), id, body.size());
        Handle(id, body);
    }
}
