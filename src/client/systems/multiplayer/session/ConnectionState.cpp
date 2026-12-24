#include "client/systems/multiplayer/session/ConnectionState.hpp"

#include <utility>

namespace perlin::session {
    void ConnectionState::Fail(std::string error) {
        report.SetError(std::move(error));
        stage = ConnectionStage::Failed;
    }

    void ConnectionState::Lose(std::string error) {
        report.SetDisconnect(-1, error, true);
        Fail(std::move(error));
    }

    void ConnectionState::Cancel() noexcept {
        cancelled.store(true, std::memory_order_release);
    }

    bool ConnectionState::Cancelled() const noexcept {
        return cancelled.load(std::memory_order_acquire);
    }

    void ConnectionState::SetPlayerName(const std::string& name) {
        playerName = name.empty() ? std::string("Perlin") : name;
    }

    void ConnectionState::SetAccount(std::shared_ptr<xbox::Account> login, std::string loginKey) {
        account = std::move(login);
        accountKey = std::move(loginKey);
    }

    void ConnectionState::SetProtocolOverride(int protocol, std::string version) {
        protocolOverride = protocol;
        versionOverride = std::move(version);
    }
}
