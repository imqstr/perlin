#pragma once
#include "client/systems/input/InputDevice.hpp"
#include "client/systems/multiplayer/session/ConnectionReport.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/systems/multiplayer/SessionPolicy.hpp"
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
    struct ConnectionState {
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
        std::string accountKey;
        std::shared_ptr<::evp_pkey_st> swapKey;
        std::string playerUuid;
        std::string serverAddress;
        std::string gameVersion;
        // The device the player uses now. The next login reports it.
        InputDevice inputDevice = InputDevice::Mouse;
        int protocolOverride = 0;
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
