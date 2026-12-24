#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/DefaultSkinGeometry.hpp"
#include "client/systems/resources/Brand.hpp"
#include "network/Uuid.hpp"
#include "network/bedrock/ClientIdentity.hpp"
#include "util/Log.hpp"

#include <optional>

namespace perlin {
    namespace {
        std::string CommandLine(const std::string& command) {
            return command.starts_with('/') ? command : "/" + command;
        }
    }

    bool bedrock::GameSession::SendChat(const std::string& message) {
        // The game drops the white space in front.
        const size_t start = message.find_first_not_of(" \t\n\v\f\r");
        if (start == std::string::npos)
            return false;
        proto::TextPacket p;
        p.category = proto::TextPacketCategory::Authored;
        p.type = proto::TextPacketType::Chat;
        p.sourceName = Connection().playerName;
        p.message = message.substr(start);
        p.xuid = Connection().onlineCreds.xuid;
        Log("bedrock", "chat> {}", p.message);
        return Send(p);
    }

    bool bedrock::GameSession::SendScriptMessage(const std::string& id, const std::string& data) {
        proto::ScriptMessagePacket p;
        p.messageId = id;
        p.data = data;
        return Send(p);
    }

    bool bedrock::GameSession::SendCommand(const std::string& command) {
        proto::CommandRequestPacket p;
        p.command = CommandLine(command);
        p.origin.type = "player";
        p.origin.uuid = net::RandomUuidV4();
        p.origin.requestId = std::string();
        p.origin.playerEntityId = 0;
        p.internal = false;
        p.version = "latest";
        Log("bedrock", "command> {}", command);
        return Send(p);
    }

    bool bedrock::GameSession::SendSettingsCommand(const std::string& command) {
        proto::SettingsCommandPacket p;
        p.commandLine = CommandLine(command);
        p.suppressOutput = false;
        Log("bedrock", "settings command> {}", command);
        return Send(p);
    }

    bool bedrock::GameSession::SendSkinUpdate() {
        const LoadedSkin& skin = Connection().skin;
        if (!Connection().InGame() || (!skin.hasSkin() && !skin.hasCape()))
            return false;
        proto::PlayerSkinPacket p;
        const int64_t ownUid = Movement().SelfUid();
        std::optional<net::Uuid> uuid;
        for (const auto& player : ServerUi().tabPlayers)
            if (ownUid != 0 && player.uid == ownUid) {
                uuid = net::ParseWireUuidKey(player.uuid);
                break;
            }
        if (!uuid) {
            Log("bedrock", "skin update not sent: local player UUID not present in the server player list");
            return false;
        }
        p.uuid = *uuid;
        const std::string skinId = brand::SentSkinId(skin);
        p.skin.skinId = skinId;
        p.skin.fullSkinId = skinId;
        if (skin.hasSkin()) {
            p.skin.skinData.width = skin.skinWidth;
            p.skin.skinData.height = skin.skinHeight;
            p.skin.skinData.data = skin.skinRgba;
        }
        if (skin.hasCape()) {
            p.skin.capeData.width = skin.capeWidth;
            p.skin.capeData.height = skin.capeHeight;
            p.skin.capeData.data = skin.capeRgba;
            p.skin.capeId = skin.capeId;
            p.skin.capeOnClassic = true;
        }
        p.skin.skinResourcePack = SkinResourcePatch(skin.slimArms);
        p.skin.armSize = proto::SkinArmSize::Wide;
        p.skin.geometryData = B64UrlDecode(kDefaultSkinGeometryB64);
        p.skin.geometryDataVersion = "0.0.0";
        p.skin.animationData = std::string();
        p.skin.skinColor = 0;
        p.skin.premium = false;
        p.skin.persona = false;
        p.skin.primaryUser = true;
        p.skin.trusted = "true";
        p.oldSkinName = bedrockSession.lastSentSkinName;
        p.skinName = skinId;
        if (!Send(p))
            return false;
        bedrockSession.lastSentSkinName = skinId;
        // Show the player's new choice until the server answers with the skin it wants.
        ServerUi().ownSkin.reset();
        return true;
    }
}
