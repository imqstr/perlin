#include "client/services/discord/DiscordService.hpp"
#include "client/services/discord/DiscordLaunch.hpp"

#include "util/Log.hpp"
#include "util/Paths.hpp"
#include "util/ServerAddress.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <string_view>

namespace perlin::services {
    namespace {
        constexpr const char* kInviteUrl = "https://discord.gg/pVE3qvXaWb";

        class RpcLink final : public DiscordService::Link {
        public:
            explicit RpcLink(const std::string& applicationId) : client(applicationId) {}
            void SetAutoAccept(bool accept) override {
                client.SetAutoAccept(accept);
            }
            std::optional<std::string> TakeJoin() override {
                return client.TakeJoin();
            }
            std::optional<discord::JoinRequest> TakeAccepted() override {
                return client.TakeAccepted();
            }
            void Set(const discord::Presence& presence) override {
                client.Set(presence);
            }

        private:
            discord::Client client;
        };
    }
    bool IsPrivateHost(const std::string& host) {
        std::string lowerHost = host;
        std::transform(lowerHost.begin(), lowerHost.end(), lowerHost.begin(), [](unsigned char c) {
            return std::tolower(c);
        });
        if (lowerHost.empty() || lowerHost == "localhost" || lowerHost.ends_with(".local") ||
            lowerHost.ends_with(".lan"))
            return true;
        if (lowerHost.contains(':'))
            return lowerHost == "::1" || lowerHost == "::" || lowerHost.starts_with("fe80:") ||
                   lowerHost.starts_with("fc") || lowerHost.starts_with("fd");
        unsigned first = 0, second = 0, third = 0, fourth = 0;
        char tail = 0;
        if (std::sscanf(lowerHost.c_str(), "%u.%u.%u.%u%c", &first, &second, &third, &fourth, &tail) == 4) {
            return first == 10 || first == 127 || first == 0 || (first == 169 && second == 254) ||
                   (first == 172 && second >= 16 && second <= 31) || (first == 192 && second == 168) ||
                   (first == 100 && second >= 64 && second <= 127);
        }
        return !lowerHost.contains('.') && !lowerHost.contains(':');
    }

    bool IsSafeAddress(const std::string& address) {
        constexpr size_t maxAddressBytes = 260;
        return !address.empty() && address.size() <= maxAddressBytes &&
               std::ranges::all_of(address, [](unsigned char c) {
                   return std::isalnum(c) || c == '.' || c == '-' || c == ':' || c == '[' || c == ']' ||
                          c == '_' || c == '/';
               });
    }

    uint32_t PartyHash(const std::string& address) {
        constexpr uint32_t fnvOffsetBasis = 2166136261u;
        constexpr uint32_t fnvPrime = 16777619u;
        uint32_t hash = fnvOffsetBasis;
        for (unsigned char c : address)
            hash = (hash ^ c) * fnvPrime;
        return hash;
    }

    std::string BareAddress(const std::string& address) {
        constexpr std::string_view httpsPrefix = "https://";
        constexpr std::string_view httpPrefix = "http://";
        std::string bare = address;
        if (bare.starts_with(httpsPrefix))
            bare.erase(0, httpsPrefix.size());
        else if (bare.starts_with(httpPrefix))
            bare.erase(0, httpPrefix.size());
        while (!bare.empty() && bare.back() == '/')
            bare.pop_back();
        return bare;
    }

    std::optional<std::string> JoinTarget(const std::string& secret) {
        if (!secret.starts_with(discord::kJoinPrefix))
            return std::nullopt;
        const std::string address = secret.substr(std::char_traits<char>::length(discord::kJoinPrefix));
        std::string host;
        uint16_t port = 0;
        if (!IsSafeAddress(address) || !ParseServerAddress(BareAddress(address), host, port) ||
            IsPrivateHost(host))
            return std::nullopt;
        return address;
    }

    discord::Presence BuildPresence(const DiscordService::Config& config,
                                    const DiscordService::Settings& settings,
                                    const DiscordService::Snapshot& snapshot, int64_t sinceUnix) {
        discord::Presence presence;
        presence.largeImage = "perlin";
        presence.largeText = std::string("Perlin ") + config.version;
        presence.startUnix = sinceUnix;

        if (snapshot.inMenus) {
            presence.details = "In the menus";
            presence.buttons.emplace_back("Discord", config.inviteUrl);
            return presence;
        }

        const bool realm = !snapshot.friendWorld && !snapshot.singleplayer &&
                           !snapshot.realmAddress.empty() && snapshot.server == snapshot.realmAddress;
        const bool direct = !snapshot.friendWorld && !snapshot.singleplayer && !realm;
        std::string host;
        uint16_t port = 0;
        const std::string bare = BareAddress(snapshot.server);
        const bool parsed = direct && ParseServerAddress(bare, host, port);
        const bool publicServer = parsed && !IsPrivateHost(host) && IsSafeAddress(snapshot.server);
        const bool showServer = publicServer && settings.showServer;

        std::string world = str::Trim(str::StripFormatting(snapshot.worldName));
        if (world.empty() && snapshot.friendWorld)
            world = str::Trim(str::StripFormatting(snapshot.friendWorldName));
        std::string location;
        if (!world.empty())
            location = world;
        else if (showServer)
            location = "on " + bare;
        else if (snapshot.singleplayer)
            location = "In singleplayer";
        else if (snapshot.friendWorld)
            location = "In a friend's world";
        else if (realm)
            location = "On a Realm";
        else
            location = "On a server";

        const std::string name = str::Trim(str::StripFormatting(snapshot.playerName));
        if (!snapshot.loadingDone) {
            presence.details = "Joining a world";
        } else {
            presence.details = name.empty() ? std::string("Playing") : "Playing as " + name;
        }
        presence.state = location;
        if (showServer && !world.empty())
            presence.largeText = bare + " - Perlin " + config.version;

        if (showServer && settings.join && snapshot.loadingDone) {
            presence.partyId = "perlin-" + std::to_string(PartyHash(snapshot.server));
            presence.partySize = std::max<int>(1, snapshot.playerCount);
            presence.partyMax = std::max(
                presence.partySize, snapshot.maxPlayers > 0 ? snapshot.maxPlayers : presence.partySize + 1);
            presence.joinSecret = discord::kJoinPrefix + snapshot.server;
        } else {
            presence.buttons.emplace_back("Discord", config.inviteUrl);
        }
        return presence;
    }

    DiscordService::Config DiscordService::RealConfig(std::string version) {
        Config result;
        result.applicationId = discord::kApplicationId;
        result.inviteUrl = kInviteUrl;
        result.version = std::move(version);
        result.executablePath = paths::ExePath();
        result.supported = [] {
            return discord::Supported();
        };
        result.connect = [] {
            return std::unique_ptr<Link>(new RpcLink(discord::kApplicationId));
        };
        result.registerLaunch = [](const std::string& id, const std::string& exe) {
            discord::RegisterLaunch(id, exe);
        };
        return result;
    }

    DiscordService::DiscordService(Config cfg, Hooks h) : config(std::move(cfg)), hooks(std::move(h)) {}

    void DiscordService::Stop() {
        link.reset();
    }

    void DiscordService::HandleJoin(const std::string& secret, const Snapshot& snapshot) {
        if (!secret.starts_with(discord::kJoinPrefix))
            return;
        const std::optional<std::string> address = JoinTarget(secret);
        if (!address) {
            Log("discord", "ignored a Discord join with an unusable address");
            return;
        }
        if (snapshot.hasSession && !snapshot.friendWorld && !snapshot.singleplayer &&
            snapshot.server == *address)
            return;
        Log("discord", "joining {} from Discord", *address);
        if (hooks.joinServer)
            hooks.joinServer(*address);
    }

    void DiscordService::Tick(Clock::time_point now, const Settings& settings, const Snapshot& snapshot) {
        if (!config.supported || !config.supported())
            return;
        if (now < nextUpdate)
            return;
        constexpr auto presenceInterval = std::chrono::seconds(1);
        nextUpdate = now + presenceInterval;
        if (!settings.presence) {
            link.reset();
            return;
        }
        if (!link) {
            link = config.connect();
            if (hooks.background && config.registerLaunch)
                hooks.background([register_ = config.registerLaunch, id = config.applicationId,
                                  exe = config.executablePath] {
                    register_(id, exe);
                });
        }
        link->SetAutoAccept(settings.join);
        while (auto secret = link->TakeJoin())
            HandleJoin(*secret, snapshot);
        while (auto request = link->TakeAccepted())
            if (hooks.notify)
                hooks.notify("Discord", request->username + " is joining you");

        // Discord displays a Unix timestamp, independent of the monotonic refresh interval.
        if (snapshot.connectGeneration != generation) {
            generation = snapshot.connectGeneration;
            since = static_cast<int64_t>(std::time(nullptr));
        }
        if (since == 0)
            since = static_cast<int64_t>(std::time(nullptr));
        link->Set(BuildPresence(config, settings, snapshot, since));
    }
}
