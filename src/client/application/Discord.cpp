#include "client/application/ClientApplication.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "util/Version.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace perlin {
    void ClientApplication::buildDiscordService() {
        services::DiscordService::Hooks hooks;
        hooks.joinServer = [this](const std::string& address) {
            serverBrowser.JoinServer(address);
        };
        hooks.notify = [this](const std::string& title, const std::string& message) {
            if (ui::UiExperiments()) {
                notifications.Push(title, message, ui::NoticeKind::Social);
                return;
            }
            toast.title = title;
            toast.message = message;
            toast.text = title + "\n" + message;
            toast.at = Clock::now();
        };
        hooks.background = [this](std::function<void()> job) {
            tasks.Run(std::move(job));
        };
        appServices.discord = std::make_unique<services::DiscordService>(
            services::DiscordService::RealConfig(kVersion), std::move(hooks));
    }

    void ClientApplication::updateDiscord() {
        services::DiscordService* service = appServices.discord.get();
        const auto now = Clock::now();
        if (!service || !service->Due(now))
            return;
        services::DiscordService::Settings settings;
        settings.presence = options.discordPresence;
        settings.join = options.discordJoin;
        settings.showServer = options.discordShowServer;

        services::DiscordService::Snapshot snapshot;
        snapshot.hasSession = session != nullptr;
        snapshot.inMenus = !session || titleScreen.active;
        snapshot.singleplayer = inSingleplayer;
        snapshot.friendWorld = serverBrowser.FriendLease() != nullptr;
        snapshot.loadingDone = loading.done;
        snapshot.server = options.server;
        snapshot.connectGeneration = connectGeneration.load();
        snapshot.realmAddress = serverBrowser.RealmAddress();
        if (const GameSession* live = OwnedSession()) {
            snapshot.worldName = live->World().Name();
            snapshot.playerName = live->Connection().playerName;
            snapshot.playerCount = static_cast<int>(live->ServerUi().PlayerCount());
        }
        if (const auto& lease = serverBrowser.FriendLease())
            snapshot.friendWorldName = lease->worldName;
        if (const ui::ServerEntry ping = serverBrowser.PingResult(options.server); ping.maxPlayers > 0)
            snapshot.maxPlayers = ping.maxPlayers;
        service->Tick(now, settings, snapshot);
    }
}
