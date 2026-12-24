#include "network/session/Session.hpp"

#include "network/session/handler/Routes.hpp"
#include "server/Server.hpp"
#include "server/player/component/CrossbowHeld.hpp"
#include "server/player/component/Playing.hpp"
#include "util/Log.hpp"

namespace perlin::server {
    namespace {
        constexpr auto kIdleTimeout = std::chrono::seconds(60);
        constexpr auto kLoginTimeout = std::chrono::seconds(60);
        constexpr auto kHeartbeat = std::chrono::seconds(5);
    }

    Session::Session(Server& server, std::shared_ptr<Connection> connection, uint64_t runtimeId)
        : ClientView(server.config, server.clock, std::move(connection), runtimeId),
          PlayerBody(server.players.Bodies(), *this), server(server), posX(server.spawn.x + 0.5),
          posY(server.spawn.y + kEyeHeight), posZ(server.spawn.z + 0.5) {}

    Session::~Session() = default;

    void Session::Close() {
        if (state == State::Closed)
            return;
        const bool wasInGame = state == State::InGame;
        state = State::Closed;
        Drop<player::Playing>();
        if (wasInGame) {
            server.presence.Leave(*this);
            server.saver.SavePlayer(*this);
        }
        connection->Close();
    }

    void Session::Handle(uint32_t id, std::span<const uint8_t> body) {
        route(id, body, *this, server);
    }

    void Session::OnInitialized() {
        if (state != State::Loading)
            return;
        state = State::InGame;
        Put<player::Playing>();
        server.presence.Join(*this);
    }

    // Ends what the player's hands are doing.
    void Session::LetGo() {
        server.digging.Stop(*this);
        StopUsing();
        Drop<player::CrossbowHeld>();
    }

    void Session::OnEmbeddedPause(bool paused) {
        if (state != State::InGame)
            return;
        // The pause menu lets go of the controls. Nothing is shot or eaten.
        if (paused)
            LetGo();
        // A paused client may send nothing for hours, and needs the time when it goes on.
        lastPacket = Clock::now();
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
        const auto now = Clock::now();
        if (server.rate.Paused() && state == State::InGame)
            lastPacket = now;
        if (!connection->Alive()) {
            Close();
            return;
        }
        if ((state == State::InGame && now - lastPacket > kIdleTimeout) ||
            (state != State::InGame && now - stateSince > kLoginTimeout)) {
            leaveReason = "Timed out";
            if (state != State::InGame)
                Log("perlite", "{} lost connection: Timed out", Label());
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
            SendTime(server.clock.WireTime());
        }
        Flush();
    }
}
