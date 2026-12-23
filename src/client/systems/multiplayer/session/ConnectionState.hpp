#pragma once
#include "client/systems/input/InputDevice.hpp"
#include "client/systems/multiplayer/session/ConnectionReport.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "network/xbox/FriendWorld.hpp"
#include "network/Stream.hpp"
#include "network/xbox/Auth.hpp"
#include <atomic>
#include <future>
#include <memory>
#include <string>
#include <thread>

struct evp_pkey_st;

namespace perlin::session {
    enum class ConnectionStage {
        Disconnected,
        Connecting,
        WaitingNetworkSettings,
        WaitingPlayStatus,
        ResourcePacks,
        InGame,
        Failed,
    };

    struct ConnectionState {
        bool InGame() const {
            return stage == ConnectionStage::InGame;
        }
        bool Failed() const {
            return stage == ConnectionStage::Failed;
        }
        void Fail(std::string error);
        // Fails, and tells the player that the connection was lost.
        void Lose(std::string error);

        // Sticky: an abandoned session must never publish another world.
        void Cancel() noexcept;
        bool Cancelled() const noexcept;

        void SetPlayerName(const std::string& name);
        void SetAccount(std::shared_ptr<xbox::Account> login, std::string loginKey = {});
        void SetProtocolOverride(int protocol, std::string version);

        std::atomic<ConnectionStage> stage{ConnectionStage::Disconnected};
        session::OutdatedSide loginRejection = session::OutdatedSide::None;

        std::future<std::pair<bool, std::string>> authTask;
        std::atomic<bool> cancelled{false};
        std::atomic<bool> transferring{false};
        bool transferRequested = false;
        bool reconnectRequested = false;
        std::thread transferThread;

        std::string transferHost;
        uint16_t transferPort = 0;
        std::string lastHost;
        uint16_t lastPort = 0;
        ConnectionReport report;

        std::shared_ptr<friendworld::Lease> friendLease;
        xbox::Credentials onlineCreds;
        std::shared_ptr<xbox::Account> account;
        std::string accountKey;
        std::string playerName = "Perlin";
        LoadedSkin skin;
        std::shared_ptr<::evp_pkey_st> swapKey;
        std::string playerUuid;
        std::string serverAddress;
        std::string gameVersion;
        // The device the player uses now. The next login reports it.
        InputDevice inputDevice = InputDevice::Mouse;
        int protocolOverride = 0;
        // Whether to join a server on an older Minecraft version, with a warning, or refuse it.
        bool joinOlderServers = true;
        std::string versionOverride;

        // The owner of the session writes it. The chunk worker reads it to encode its replies.
        std::atomic<net::context::Settings> codec{net::context::Settings{}};

        int Protocol() const {
            return codec.load().protocol;
        }

        void SetProtocol(int protocol) {
            codec.store({protocol, codec.load().shieldItemId});
        }

        void SetShieldItem(int32_t id) {
            codec.store({codec.load().protocol, id});
        }
    };
}
