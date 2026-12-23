#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    GameSession::GameSession(BlockPalette& palette) : blockPalette(palette) {}

    void GameSession::Retire() {
        CancelConnect();
        Disconnect();
    }

    const session::LocalPlayerState& GameSession::Player() const {
        return playerState;
    }

    const session::WorldState& GameSession::World() const {
        return worldState;
    }

    const session::ServerUiState& GameSession::ServerUi() const {
        return serverUi;
    }

    const session::MovementState& GameSession::Movement() const {
        return motionState;
    }

    const session::LoadingProgress& GameSession::Loading() const {
        return loadProgress;
    }

    const char* GameSession::PacketName(uint32_t id) {
        return proto::PacketName(id);
    }

    void GameSession::SetDisconnectInfo(int reason, const std::string& message, bool lost) {
        connectionState.report.SetDisconnect(reason, message, lost);
    }

    void GameSession::LoseConnection(std::string error) {
        SetDisconnectInfo(-1, error, true);
        FailConnect(std::move(error));
    }

    void GameSession::CancelConnect() noexcept {
        connectionState.cancelled.store(true, std::memory_order_release);
    }

    bool GameSession::Cancelled() const noexcept {
        return connectionState.cancelled.load(std::memory_order_acquire);
    }

    bool GameSession::Transferring() const {
        return connectionState.transferring;
    }

    std::string GameSession::ServerAddress() const {
        return connectionState.serverAddress;
    }

    std::string GameSession::GameVersion() const {
        return connectionState.gameVersion;
    }

    GameSession::State GameSession::GetState() const {
        return state;
    }

    std::string GameSession::LastError() const {
        return connectionState.report.Error();
    }

    GameSession::DisconnectInfo GameSession::GetDisconnectInfo() const {
        return connectionState.report.Disconnect();
    }

    int GameSession::ServerProtocol() const {
        return connectionState.Protocol();
    }

    const std::string& GameSession::PlayerName() const {
        return playerName;
    }

    const std::string& GameSession::PlayerUuid() const {
        return connectionState.playerUuid;
    }

    void GameSession::SetPlayerName(const std::string& name) {
        playerName = name.empty() ? std::string("Perlin") : name;
    }

    void GameSession::FailConnect(std::string error) {
        connectionState.report.SetError(std::move(error));
        state = State::Failed;
    }

    void GameSession::SetFriendLease(std::shared_ptr<friendworld::Lease> lease) {
        connectionState.friendLease = std::move(lease);
    }

    void GameSession::SetSkin(LoadedSkin loaded) {
        skin = std::move(loaded);
    }

    const LoadedSkin& GameSession::Skin() const {
        return skin;
    }

    void GameSession::SetAccount(std::shared_ptr<xbox::Account> a, std::string loginKey) {
        account = std::move(a);
        connectionState.accountKey = std::move(loginKey);
    }

    void GameSession::SetInputDevice(InputDevice device) {
        connectionState.inputDevice = device;
    }

    void GameSession::SetJoinOlderServers(bool on) {
        connectionState.joinOlderServers = on;
    }

    void GameSession::SetProtocolOverride(int protocol, std::string version) {
        connectionState.protocolOverride = protocol;
        connectionState.versionOverride = std::move(version);
    }

    float GameSession::TransportPingMs() const {
        return networkStats.transportPingMs.load(std::memory_order_relaxed);
    }

    uint64_t GameSession::PacketsSent() const {
        return networkStats.txPackets;
    }

    uint64_t GameSession::BytesSent() const {
        return networkStats.txBytes;
    }

    uint64_t GameSession::BytesReceived() const {
        return networkStats.ReceiveTotals().bytes;
    }

    uint64_t GameSession::PacketsReceived() const {
        return networkStats.ReceiveTotals().packets;
    }
}
