#include "network/session/SessionInternal.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <perlin/peer_api.hpp>

namespace perlin::server {
    Session::Session(Server& server, std::shared_ptr<Connection> connection, uint64_t runtimeId)
        : server(server), connection(std::move(connection)), runtimeId(runtimeId),
          skin(std::make_unique<proto::Skin>()) {
        address = this->connection->Describe();
        posX = server.spawn.x + 0.5;
        posZ = server.spawn.z + 0.5;
        posY = server.spawn.y + kEyeHeight;
    }

    Session::~Session() = default;

    const proto::Skin& Session::GetSkin() const {
        return *skin;
    }

    bool Session::MayQueue(uint32_t id, size_t size) const {
        if (state == State::Closed)
            return false;
        const ServerConfig& cfg = server.config;
        if (cfg.debugLogPackets && state != State::InGame)
            Log("perlite", "{} <- packet {} ({} bytes)", name, id, size);
        return true;
    }

    void Session::Queue(uint32_t id, const std::vector<uint8_t>& body) {
        if (connection->CarriesPackets())
            Queue(id, std::vector<uint8_t>(body));
        else if (MayQueue(id, body.size()))
            BatchCodec::AppendPacket(outgoing, id, body);
    }

    void Session::Queue(uint32_t id, std::vector<uint8_t>&& body) {
        if (!connection->CarriesPackets())
            Queue(id, std::as_const(body));
        else if (MayQueue(id, body.size()))
            packets.push_back({id, std::move(body)});
    }

    void Session::Flush() {
        if (state == State::Closed)
            return;
        if (!packets.empty() && !connection->SendPackets(packets))
            Close();
        if (outgoing.empty())
            return;
        std::vector<uint8_t> wire = codec.Seal(outgoing);
        outgoing.clear();
        if (cipher.Active())
            wire = cipher.Encrypt(wire);
        if (!connection->Send(wire.data(), wire.size(), true))
            Close();
    }

    void Session::SendImmediate(uint32_t id, const std::vector<uint8_t>& body) {
        if (connection->CarriesPackets()) {
            Queue(id, body);
            Flush();
            return;
        }
        std::vector<uint8_t> content;
        BatchCodec::AppendPacket(content, id, body);
        std::vector<uint8_t> wire = codec.Seal(content);
        if (cipher.Active())
            wire = cipher.Encrypt(wire);
        connection->Send(wire.data(), wire.size(), true);
    }

    void Session::Close() {
        if (state == State::Closed)
            return;
        const bool wasInGame = state == State::InGame;
        state = State::Closed;
        if (wasInGame) {
            server.presence.Leave(*this);
            server.saver.SavePlayer(*this);
        }
        connection->Close();
    }

    void Session::Kick(const std::string& reason) {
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

    void Session::OnMessage(std::span<const uint8_t> received) {
        if (state == State::Closed)
            return;
        lastPacket = std::chrono::steady_clock::now();
        std::vector<uint8_t> batch(received.begin(), received.end());
        const auto offset = codec.Open(batch, &cipher);
        if (!offset) {
            LogWarn("perlite", "{}: {}, closing", connection->Describe(), offset.error());
            Close();
            return;
        }
        if (server.config.packetRateLimiter && !connection->Local()) {
            const auto now = std::chrono::steady_clock::now();
            if (now - rateWindow >= std::chrono::seconds(1)) {
                rateStrikes = rateCount > kPacketsPerSecond ? rateStrikes + 1 : 0;
                rateWindow = now;
                rateCount = 0;
            }
            if (rateStrikes >= 3) {
                LogWarn("perlite", "{} sent too many packets, disconnecting",
                        (name.empty() ? connection->Describe() : name));
                Kick("disconnectionScreen.badPacket");
                return;
            }
        }
        const auto content = std::span<const uint8_t>(batch).subspan(*offset);
        const bool ok = BatchCodec::Split(content, [this](uint32_t id, std::span<const uint8_t> body) {
            rateCount++;
            if (state != State::Closed)
                Dispatch(id, body);
        });
        if (!ok) {
            LogWarn("perlite", "{}: truncated batch, closing", connection->Describe());
            Close();
        }
    }

    void Session::OnPacket(uint32_t id, std::span<const uint8_t> body) {
        if (state == State::Closed)
            return;
        lastPacket = std::chrono::steady_clock::now();
        Dispatch(id, body);
    }

    void Session::Dispatch(uint32_t id, std::span<const uint8_t> body) {
        const std::string who = name.empty() ? connection->Describe() : name;
        if (server.config.debugLogPackets && state != State::InGame)
            Log("perlite", "{} -> packet {} ({} bytes)", who, id, body.size());
        // A private host pause freezes gameplay, not the transport. Process
        // chunk-radius changes and keepalives even with the menu open. Input
        // queued before the pause event was already processed in order.
        if (server.rate.Paused() && state == State::InGame) {
            switch (id) {
            case proto::RequestChunkRadiusPacket::kId:
            case proto::TickSyncPacket::kId:
            case proto::NetworkStackLatencyPacket::kId:
            case proto::PacketViolationWarningPacket::kId:
            case proto::DisconnectPacket::kId:
            case proto::ClientCacheStatusPacket::kId:
            case proto::PlayerSkinPacket::kId:
            case proto::PlayerActionPacket::kId:     // only dimension ACK is accepted while paused
            case proto::ItemStackRequestPacket::kId: // acknowledge/reject, never mutate
                break;
            default:
                return;
            }
        }
        switch (id) {
        case proto::PacketViolationWarningPacket::kId: {
            // The client could not read a packet we sent; it names the packet and the reason.
            proto::PacketViolationWarningPacket w;
            if (Decode(body, w))
                LogWarn("perlite", "{}: client rejected packet {} (type {}, severity {}): {}", who,
                        w.packetId, static_cast<int>(w.violationType), static_cast<int>(w.severity),
                        w.reason);
            else
                LogWarn("perlite", "{}: client sent a packet violation warning", who);
            break;
        }
        case proto::DisconnectPacket::kId: {
            proto::DisconnectPacket d;
            if (Decode(body, d))
                Log("perlite", "{} disconnected: reason {}{}", who, static_cast<int>(d.reason),
                    (d.message.empty() ? std::string() : " \"" + d.message + "\""));
            break;
        }
        case proto::RequestNetworkSettingsPacket::kId:
            OnRequestSettings(body);
            break;
        case proto::LoginPacket::kId:
            OnLogin(body);
            break;
        case proto::ResourcePackClientResponsePacket::kId:
            OnPackResponse(body);
            break;
        case proto::ResourcePackChunkRequestPacket::kId:
            OnPackChunkRequest(body);
            break;
        case proto::RequestChunkRadiusPacket::kId:
            OnChunkRadius(body);
            break;
        case proto::SetLocalPlayerAsInitializedPacket::kId:
            OnInitialized();
            break;
        case proto::TextPacket::kId:
            OnText(body);
            break;
        case proto::CommandRequestPacket::kId:
            OnCommand(body);
            break;
        case proto::ScriptMessagePacket::kId: {
            proto::ScriptMessagePacket m;
            if (Decode(body, m) && state == State::InGame && m.messageId.starts_with("perlin:") &&
                m.messageId.size() <= 7 + 64 && m.data.size() <= 65536)
                OnModChannel(m.messageId.substr(7), m.data);
            break;
        }
        case proto::PlayerAuthInputPacket::kId:
            OnAuthInput(body);
            break;
        case proto::MovePlayerPacket::kId:
            OnMovePlayer(body);
            break;
        case proto::ItemStackRequestPacket::kId:
            OnStackRequest(body);
            break;
        case proto::ToggleCrafterSlotRequestPacket::kId: {
            proto::ToggleCrafterSlotRequestPacket request;
            if (state == State::InGame && Decode(body, request))
                server.windows.ToggleCrafterSlot(
                    *this, {dimension, request.position.x, request.position.y, request.position.z},
                    request.slot, request.disabled);
            break;
        }
        case proto::MobEquipmentPacket::kId:
            OnMobEquipment(body);
            break;
        case proto::InventoryTransactionPacket::kId:
            OnTransaction(body);
            break;
        case proto::PlayerActionPacket::kId:
            OnPlayerAction(body);
            break;
        case proto::BlockPickRequestPacket::kId:
            OnPickBlock(body);
            break;
        case proto::InteractPacket::kId:
            OnInteract(body);
            break;
        case proto::ContainerClosePacket::kId:
            OnContainerClose(body);
            break;
        case proto::AnimatePacket::kId:
            OnAnimate(body);
            break;
        case proto::PlayerSkinPacket::kId:
            OnPlayerSkin(body);
            break;
        case proto::TickSyncPacket::kId:
            OnTickSync(body);
            break;
        case proto::NetworkStackLatencyPacket::kId:
            OnLatency(body);
            break;
        case proto::EmotePacket::kId:
            OnEmote(body);
            break;
        case proto::LevelSoundEventPacket::kId:
            OnSound(body);
            break;
        case proto::RespawnPacket::kId:
            OnRespawn(body);
            break;
        case proto::ModalFormResponsePacket::kId:
            OnFormResponse(body);
            break;
        case proto::ClientToServerHandshakePacket::kId:
            OnClientHandshake();
            break;
        case proto::ClientCacheStatusPacket::kId:
        default:
            break;
        }
    }

    void Session::OnModChannel(const std::string& channel, const std::string& body) {
        if (channel == "perlin:hello") {
            // A client mod for content: it hears of all content from now on.
            contentClient = true;
            contentClientRevision = ::perlin::peer_api::ParseRevision(body);
            if (contentClientRevision >= 8)
                SendModChannel("perlin:api", std::to_string(abi::kApiRevision));
            server.content.Announce();
        } else if (!channel.starts_with("perlin:")) {
            server.events.ModChannel(*this, channel, body);
        }
    }

    void Session::OnEmbeddedPause(bool paused) {
        if (state != State::InGame)
            return;
        // The pause menu releases held controls. Cancel transient item use
        // without firing a charged projectile or completing a food action.
        if (paused) {
            StopBreaking();
            StopUsing();
            crossbowAwaitRelease = false;
        }
        // A paused connection can legitimately have no movement packets for
        // hours. Reset its idle timer and send the authoritative time now.
        lastPacket = std::chrono::steady_clock::now();
        lastHeartbeat = {};
    }

    void Session::Serve() {
        if (connection->CarriesPackets() && (state == State::Loading || state == State::InGame))
            StreamChunks();
        Flush();
    }

    void Session::Tick() {
        if (state == State::Closed)
            return;
        const bool paused = server.rate.Paused();
        if (state == State::InGame && !paused)
            SurvivalTick();
        const auto now = std::chrono::steady_clock::now();
        if (paused && state == State::InGame)
            lastPacket = now;
        if (!connection->Alive()) {
            Close();
            return;
        }
        if ((state == State::InGame && now - lastPacket > kIdleTimeout) ||
            (state != State::InGame && now - stateSince > kLoginTimeout)) {
            leaveReason = "Timed out";
            if (state != State::InGame)
                Log("perlite", "{} lost connection: Timed out",
                    (name.empty() ? connection->Describe() : name));
            Close();
            return;
        }
        const uint32_t idleMinutes = server.config.idleTimeoutMinutes;
        if (idleMinutes > 0 && state == State::InGame && !server.config.loopbackOnly &&
            now - lastActive > std::chrono::minutes(idleMinutes)) {
            Log("perlite", "{} kicked: idle for {} minutes", name, idleMinutes);
            leaveReason = "Kicked for being idle";
            Kick("disconnectionScreen.idleTimeout");
            return;
        }
        if (state == State::Loading || state == State::InGame)
            StreamChunks();
        if (state == State::InGame && now - lastHeartbeat > kHeartbeat) {
            lastHeartbeat = now;
            proto::SetTimePacket t;
            t.time = server.clock.WireTime();
            Send(t);
        }
        Flush();
    }
}
