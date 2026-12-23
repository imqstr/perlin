#pragma once
#include "client/systems/multiplayer/session/Views.hpp"

#include <mutex>
#include <string>
#include <utility>

namespace perlin::session {
    // Why a connection ended. The render thread shows it while a worker still owns the session.
    class ConnectionReport {
    public:
        std::string Error() const {
            std::lock_guard lock(mutex);
            return error;
        }

        DisconnectInfo Disconnect() const {
            std::lock_guard lock(mutex);
            return disconnect;
        }

        void SetError(std::string text) {
            std::lock_guard lock(mutex);
            error = std::move(text);
        }

        void Clear() {
            std::lock_guard lock(mutex);
            error.clear();
            disconnect = {};
        }

        // A server's own reason stays when the transport closes after it.
        void SetDisconnect(int reason, const std::string& message, bool lost) {
            std::lock_guard lock(mutex);
            if (disconnect.happened && (!lost || !disconnect.connectionLost)) {
                return;
            }
            disconnect.happened = true;
            disconnect.reason = reason;
            disconnect.message = message;
            disconnect.connectionLost = lost;
        }

        void SetOutdated(int who, const std::string& serverVersion, int serverProtocol,
                         const std::string& clientVersion, int clientProtocol) {
            std::lock_guard lock(mutex);
            disconnect.happened = true;
            disconnect.outdated = who;
            disconnect.serverVersion = serverVersion;
            disconnect.serverProtocol = serverProtocol;
            disconnect.clientVersion = clientVersion;
            disconnect.clientProtocol = clientProtocol;
        }

    private:
        mutable std::mutex mutex;
        std::string error;
        DisconnectInfo disconnect;
    };
}
