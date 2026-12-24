#pragma once
#include "client/systems/input/InputDevice.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "protocol/Packets.hpp"

#include <optional>
#include <string>

namespace perlin {
    class ClientIdentity;
    namespace xbox {
        struct Credentials;
    }
}

namespace perlin::bedrock {
    std::optional<proto::LoginPacket>
    BuildOfflineLogin(int protocol, const std::string& playerName, const std::string& gameVersion,
                      const std::string& serverAddress, ClientIdentity& identity, int maxViewDistance,
                      InputDevice inputDevice, const LoadedSkin& loadedSkin, const xbox::Credentials* online,
                      const std::string& nonce, const std::string& playerUuid, std::string& error);
}
