#include "network/session/Session.hpp"
#include "network/auth/Handshake.hpp"
#include "network/auth/LoginVerifier.hpp"
#include "network/session/Decode.hpp"
#include "network/session/Skins.hpp"
#include "protocol/Version.hpp"
#include "server/Server.hpp"
#include "server/player/component/Permissions.hpp"
#include "util/Log.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/VoxelShapes.hpp"
#include "server/ServerData.hpp"
#include "server/JoinTerrain.hpp"
#include "server/vanilla/BedrockData.hpp"

namespace perlin::server {
    void Session::OnRequestSettings(std::span<const uint8_t> body) {
        proto::RequestNetworkSettingsPacket req;
        if (state != State::AwaitSettings || !Decode(body, req)) {
            Close();
            return;
        }
        if (req.clientProtocol != kBedrockProtocol) {
            proto::PlayStatusPacket p;
            p.status = req.clientProtocol < kBedrockProtocol ? proto::PlayStatusPacketStatus::FailedClient
                                                             : proto::PlayStatusPacketStatus::FailedSpawn;
            std::vector<uint8_t> out;
            net::EncodeChecked(p, out);
            SendImmediate(proto::PlayStatusPacket::kId, out);
            Log("perlite", "{}: protocol {} rejected (server speaks {})", connection->Describe(),
                req.clientProtocol, kBedrockProtocol);
            Close();
            return;
        }
        proto::NetworkSettingsPacket settings;
        settings.compressionThreshold = server.config.compressionThreshold;
        settings.compressionAlgorithm = server.config.compressionAlgorithm == "snappy"
                                            ? proto::NetworkSettingsPacketCompressionAlgorithm::Snappy
                                            : proto::NetworkSettingsPacketCompressionAlgorithm::Deflate;
        std::vector<uint8_t> out;
        net::EncodeChecked(settings, out);
        SendImmediate(proto::NetworkSettingsPacket::kId, out);
        codec.EnableCompression(settings.compressionThreshold,
                                static_cast<uint16_t>(settings.compressionAlgorithm));
        state = State::AwaitLogin;
        stateSince = std::chrono::steady_clock::now();
    }

    void Session::OnLogin(std::span<const uint8_t> body) {
        proto::LoginPacket login;
        if (state != State::AwaitLogin || !Decode(body, login)) {
            Close();
            return;
        }
        const auth::Login login2 =
            connection->CarriesPackets()
                ? auth::ReadLocalLogin(login.tokens.identity, login.tokens.client)
                : auth::VerifyLogin(login.tokens.identity, login.tokens.client,
                                    server.config.authRootKeys.empty() ? auth::DefaultRootKeys()
                                                                       : server.config.authRootKeys);
        if (!login2.chainValid) {
            LogWarn("perlite", "{}: login rejected: {}", connection->Describe(), login2.error);
            Kick("Invalid login");
            return;
        }
        if (server.config.RequiresXboxAuth(connection->Local())) {
            std::string why;
            if (!login2.xboxVerified) {
                why = "not signed in to Xbox Live";
            } else if (!connection->offerSdp.empty() &&
                       !auth::VerifyOfferBinding(connection->offerSdp, login2.clientKey, why)) {
            } else {
                why.clear();
            }
            if (!why.empty()) {
                Log("perlite", "{}: refused: {}", connection->Describe(), why);
                proto::DisconnectPacket d;
                d.reason = proto::DisconnectFailReason::NotAuthenticated;
                d.message = "This server requires you to be signed in to Xbox Live";
                d.filteredMessage = d.message;
                Send(d);
                Flush();
                Close();
                return;
            }
        }
        name = login2.name;
        xuid = login2.xuid;
        std::string uuidText = login2.uuid;
        const json::View clientData = login2.clientData.root();
        const bool haveClient = login2.clientDataValid;
        if (name.empty() && haveClient)
            name = clientData["ThirdPartyName"].str();
        if (name.empty()) {
            Kick("Invalid login: no player name");
            return;
        }
        for (char& c : name)
            if (static_cast<unsigned char>(c) < 0x20)
                c = ' ';
        if (name.size() > 32)
            name.resize(32);
        uuid = ParseUuid(uuidText, runtimeId);
        skin = SkinFromClientData(haveClient ? clientData : json::View());
        {
            // Mojang's BuildPlatform: Google 1, iOS 2, OSX 3, Amazon 4, Win32 8, Dedicated 9,
            // Sony 11, Nintendo 12, Xbox 13, Linux 15, Unknown -1. Anything else is rejected.
            const int64_t os = haveClient ? clientData["DeviceOS"].int64(-1) : -1;
            static constexpr int32_t kValid[] = {1, 2, 3, 4, 8, 9, 11, 12, 13, 15, -1};
            buildPlatform = -1;
            for (int32_t v : kValid)
                if (os == v)
                    buildPlatform = v;
        }
        const bool isOperator = server.access.IsOperator(name, xuid);
        Get<player::Permissions>() = {.isOperator = isOperator,
                                      .isVisitor = !server.config.loopbackOnly && !isOperator &&
                                                   server.access.PermissionOf(name, xuid) == "visitor"};
        Get<player::GameMode>().id = server.config.gameMode;

        if (server.config.whitelist && !server.config.loopbackOnly &&
            !server.access.allowed.Contains(name, xuid)) {
            Log("perlite", "{} refused: not on the allowlist", name);
            Kick("disconnectionScreen.notAllowed");
            return;
        }
        if (!server.config.loopbackOnly && server.access.bannedAddresses.Contains(connection->RemoteIp())) {
            Log("perlite", "{} refused: address {} is banned", name, connection->RemoteIp());
            Kick("You are banned from this server.");
            return;
        }
        if (server.access.banned.Contains(name, xuid) && !server.config.loopbackOnly) {
            Log("perlite", "{} refused: banned", name);
            Kick("You are banned from this server.");
            return;
        }
        if (std::string reason; server.events.PreLogin(*this, reason)) {
            Log("perlite", "{} refused by a plugin", name);
            Kick(reason.empty() ? "disconnectionScreen.noReason" : reason);
            return;
        }
        if (server.players.Over(server.config.maxPlayers) && !server.access.IgnoresPlayerLimit(name, xuid)) {
            proto::PlayStatusPacket p;
            p.status = proto::PlayStatusPacketStatus::FailedServerFull;
            Send(p);
            Flush();
            Close();
            return;
        }
        if (Session* other = server.players.FindByName(name); other && other != this && other->InGame()) {
            Kick("A player with this name is already connected");
            return;
        }

        clientKey = login2.clientKey;
        Log("perlite", "UUID of player {} is {}", name, uuidText);
        if (server.config.networkEncryption && (!connection->Local() || server.config.encryptLocal) &&
            !clientKey.empty()) {
            const auto exchange = auth::StartHandshake(clientKey);
            if (!exchange) {
                LogWarn("perlite", "{}: encryption handshake failed: {}", name, exchange.error());
                Kick("disconnectionScreen.notAuthenticated");
                return;
            }
            Flush();
            proto::ServerToClientHandshakePacket handshake;
            handshake.token = exchange->token;
            std::vector<uint8_t> out;
            net::EncodeChecked(handshake, out);
            SendImmediate(proto::ServerToClientHandshakePacket::kId, out);
            if (!connection->SecureTransport() && !cipher.InitWithKey(exchange->key.data())) {
                Close();
                return;
            }
            state = State::AwaitHandshake;
            stateSince = std::chrono::steady_clock::now();
            return;
        }
        CompleteLogin();
    }

    void Session::OnClientHandshake() {
        if (state != State::AwaitHandshake) {
            Kick("disconnectionScreen.unexpectedPacket");
            return;
        }
        CompleteLogin();
    }

    void Session::CompleteLogin() {
        server.saver.LoadPlayer(*this);
        if (server.config.loopbackOnly && connection->Local())
            PreloadJoinTerrain(server.dimensions.World(dimension), posX, posZ);
        proto::PlayStatusPacket ok;
        ok.status = proto::PlayStatusPacketStatus::LoginSuccess;
        Send(ok);
        SendResourcePacks();
        state = State::ResourcePacks;
        stateSince = std::chrono::steady_clock::now();
    }

    void Session::SendResourcePacks() {
        proto::ResourcePacksInfoPacket info;
        server.packs.FillInfo(info);
        Send(info);
    }

    void Session::OnPackResponse(std::span<const uint8_t> body) {
        proto::ResourcePackClientResponsePacket r;
        if (!Decode(body, r)) {
            Close();
            return;
        }
        using Status = proto::ResourcePackClientResponsePacketResponseStatus;
        switch (r.responseStatus) {
        case Status::Refused:
            if (server.packs.Required() && !server.packs.Packs().empty()) {
                Kick("disconnectionScreen.noReason");
                break;
            }
            {
                proto::ResourcePackStackPacket stack;
                stack.gameVersion = "*";
                Send(stack);
                state = State::ResourceStack;
            }
            break;
        case Status::SendPacks: {
            bool any = false;
            if (r.resourcepackids)
                for (const std::string& id : *r.resourcepackids) {
                    proto::ResourcePackDataInfoPacket info;
                    if (!server.packs.DataInfo(id, info)) {
                        Kick("disconnectionScreen.resourcePack");
                        return;
                    }
                    Send(info);
                    any = true;
                }
            if (!any)
                Kick("disconnectionScreen.resourcePack");
            break;
        }
        case Status::HaveAllPacks: {
            proto::ResourcePackStackPacket stack;
            server.packs.FillStack(stack);
            Send(stack);
            state = State::ResourceStack;
            break;
        }
        case Status::Completed:
            if (state == State::ResourceStack || state == State::ResourcePacks) {
                SendStartGame();
                SendWorldSetup();
                state = State::Loading;
                stateSince = std::chrono::steady_clock::now();
            }
            break;
        }
    }

    void Session::OnPackChunkRequest(std::span<const uint8_t> body) {
        proto::ResourcePackChunkRequestPacket r;
        if (!Decode(body, r) || (state != State::ResourcePacks && state != State::ResourceStack))
            return;
        proto::ResourcePackChunkDataPacket chunk;
        if (!server.packs.Chunk(r.packId, r.chunkIndex, chunk)) {
            Kick("disconnectionScreen.resourcePack");
            return;
        }
        Send(chunk);
        Flush();
    }

    void Session::SendStartGame() {
        {
            proto::JigsawStructureDataPacket jigsaw;
            jigsaw.structureData.bytes = serverdata::JigsawStructureDataNbt();
            Send(jigsaw);
        }
        Send(VoxelShapes::Instance().Packet());
        const ServerConfig& cfg = server.config;
        proto::StartGamePacket g;
        g.entityId = static_cast<int64_t>(runtimeId);
        g.runtimeEntityId = runtimeId;
        g.playerGamemode = static_cast<proto::GameMode>(GameMode());
        g.playerPosition = {static_cast<float>(posX), static_cast<float>(posY), static_cast<float>(posZ)};
        g.rotation = {0.0f, 0.0f};
        g.seed = cfg.seed;
        g.biomeType = 0;
        g.biomeName = "plains";
        g.dimension = static_cast<proto::StartGamePacketDimension>(dimension);
        g.generator = cfg.generator == "flat" ? 2 : 1;
        g.worldGamemode = static_cast<proto::GameMode>(cfg.gameMode);
        g.difficulty = cfg.difficulty;
        g.hardcore = cfg.hardcore;
        g.spawnPosition = {static_cast<int32_t>(std::floor(server.spawn.x)),
                           static_cast<int32_t>(std::floor(server.spawn.y)),
                           static_cast<int32_t>(std::floor(server.spawn.z))};
        g.achievementsDisabled = true;
        g.rainLevel = server.weather.Raining() ? 1.0f : 0.0f;
        g.lightningLevel = server.weather.Thundering() ? 1.0f : 0.0f;
        g.isMultiplayer = true;
        g.broadcastToLan = false;
        g.enableCommands = true;
        g.permissionLevel = Operator()  ? proto::PermissionLevel::Operator
                            : Visitor() ? proto::PermissionLevel::Visitor
                                        : proto::PermissionLevel::Member;
        g.serverChunkTickRange = static_cast<int32_t>(cfg.tickDistance);
        g.chatRestrictionLevel =
            cfg.chatRestriction == "Disabled"  ? proto::StartGamePacketChatRestrictionLevel::Disabled
            : cfg.chatRestriction == "Dropped" ? proto::StartGamePacketChatRestrictionLevel::Dropped
                                               : proto::StartGamePacketChatRestrictionLevel::None;
        g.gameVersion = kBedrockVersion;
        g.levelId = cfg.levelName;
        g.worldName = cfg.name;
        g.currentTick = static_cast<int64_t>(server.clock.tick);
        g.multiplayerCorrelationId = "";
        g.rewindHistorySize = 40;
        g.serverAuthoritativeInventory = true;
        g.engine = "Perlite";
        g.blockNetworkIdsAreHashes = true;
        for (const NamedNbt& block : BedrockData::Instance().BlockProperties()) {
            proto::BlockPropertiesEntry entry;
            entry.name = block.name;
            entry.state.bytes = block.nbt;
            g.blockProperties.push_back(std::move(entry));
        }
        for (const auto& item : BlockCatalog::Instance().Items()) {
            if (!item.custom || !item.block)
                continue;
            proto::BlockPropertiesEntry entry;
            entry.name = item.name;
            entry.state.bytes = item.custom->BlockProperties();
            g.blockProperties.push_back(std::move(entry));
        }
        g.serverIdentifier = cfg.name;
        Send(g);
    }

    void Session::SendWorldSetup() {
        proto::SetTimePacket t;
        t.time = server.clock.WireTime();
        Send(t);
        Queue(proto::ItemRegistryPacket::kId, server.itemPackets.registry);
        {
            proto::AvailableEntityIdentifiersPacket ids;
            ids.nbt.bytes = serverdata::EntityIdentifiersNbt();
            Send(ids);
        }
        Send(proto::CameraPresetsPacket{});
        Send(proto::TrimDataPacket{});
        Send(serverdata::BiomeDefinitions());
        SendAttributes();
        SendAbilities();
        {
            SendDifficulty(server.config.difficulty);
            proto::SetCommandsEnabledPacket commandsOn;
            commandsOn.enabled = true;
            Send(commandsOn);
        }
        SendInventory();
        Queue(proto::CreativeContentPacket::kId, server.itemPackets.creative);
        if (!Recipes::Instance().CraftingDataBody().empty())
            Queue(proto::CraftingDataPacket::kId, Recipes::Instance().CraftingDataBody());
        {
            proto::PlayerListPacket self;
            proto::PlayerRecord rec;
            rec.type = proto::PlayerRecordType::Add;
            rec.uuid.bytes = uuid;
            rec.entityUniqueId = static_cast<int64_t>(runtimeId);
            rec.username = name;
            rec.xboxUserId = xuid;
            rec.buildPlatform = buildPlatform;
            rec.skinData = skin;
            rec.playerColor = -1;
            rec.isHost = false;
            self.records.push_back(std::move(rec));
            Send(self);
        }
        SendCommands();
    }
}
