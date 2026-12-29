#include "client/features/servers/ServerBrowser.hpp"
#include "client/features/servers/ServerStatusProbe.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/ui/ConnectionMessages.hpp"
#include "network/xbox/Featured.hpp"
#include "network/xbox/Friends.hpp"
#include "network/http/Http.hpp"
#include "network/nethernet/Interfaces.hpp"
#include "network/nethernet/NetherNet.hpp"
#include "network/xbox/Realms.hpp"
#include "network/xbox/Auth.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"
#include "util/Paths.hpp"
#include "util/ServerAddress.hpp"
#include "network/java/JavaTarget.hpp"
#include "network/java/JavaConnection.hpp"
#include "network/java/JavaForgeStatus.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include "util/ResourcePaths.hpp"
#include "util/Strings.hpp"
#include <charconv>
#include <filesystem>
#include <future>
#include <span>
#include <thread>

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

namespace perlin::servers {
    ServerBrowser::ServerBrowser(Deps d)
        : options(d.options), uiAssets(d.uiAssets), tasks(d.tasks),
          activeIsMicrosoft(std::move(d.activeIsMicrosoft)), activeAuthPath(std::move(d.activeAuthPath)),
          setStatusHint(std::move(d.setStatusHint)), hideTitle(std::move(d.hideTitle)),
          connect(std::move(d.connect)), accountEditionError(std::move(d.accountEditionError)) {}

    namespace {
        std::filesystem::path FeaturedDir() {
            return std::filesystem::path(paths::DataDir()) / "featured";
        }

        std::filesystem::path FeaturedLogoPath(const std::string& url) {
            uint64_t h = 1469598103934665603ull;
            for (const unsigned char c : url)
                h = (h ^ c) * 1099511628211ull;
            return FeaturedDir() / "logos" / (std::to_string(h) + ".png");
        }

        void SaveFeatured(const std::vector<featured::Server>& list) {
            json::Value servers = json::Value::MakeArray();
            for (const featured::Server& f : list) {
                json::Value e = json::Value::MakeObject();
                e.Set("name", json::Value(f.name));
                e.Set("description", json::Value(f.description));
                e.Set("host", json::Value(f.host));
                e.Set("port", json::Value(static_cast<double>(f.port)));
                if (!f.experienceId.empty())
                    e.Set("experienceId", json::Value(f.experienceId));
                e.Set("logo", json::Value(f.logoUrl));
                e.Set("ranked", json::Value(f.ranked));
                e.Set("rank", json::Value(static_cast<double>(f.rank)));
                if (f.playerCount >= 0)
                    e.Set("playerCount", json::Value(static_cast<double>(f.playerCount)));
                servers.Push(std::move(e));
            }
            json::Value root = json::Value::MakeObject();
            root.Set("servers", std::move(servers));
            std::error_code ec;
            std::filesystem::create_directories(FeaturedDir(), ec);
            file::Write(FeaturedDir() / "servers.json", root.Dump(2));
        }

        bool LoadFeatured(std::vector<featured::Server>& out) {
            std::string text, error;
            json::Value root;
            if (!file::Read(FeaturedDir() / "servers.json", text) || !json::Value::Parse(text, root, error))
                return false;
            const json::Value* servers = root.Find("servers");
            if (!servers || !servers->IsArray())
                return false;
            for (const json::Value& e : servers->ArrayOrEmpty()) {
                featured::Server f;
                const auto str = [&](const char* key) {
                    const json::Value* v = e.Find(key);
                    return v ? v->StringOr("") : std::string();
                };
                f.name = str("name");
                f.description = str("description");
                f.host = str("host");
                f.experienceId = featured::NormalizeExperienceId(str("experienceId"));
                f.logoUrl = str("logo");
                if (const json::Value* v = e.Find("port"); v && v->IsNumber())
                    f.port = static_cast<uint16_t>(v->NumberOr());
                if (const json::Value* v = e.Find("ranked"))
                    f.ranked = v->BoolOr(false);
                if (const json::Value* v = e.Find("rank"); v && v->IsNumber())
                    f.rank = static_cast<int>(v->NumberOr());
                if (const json::Value* v = e.Find("playerCount"); v && v->IsNumber())
                    f.playerCount = static_cast<int>(v->NumberOr());
                if (!f.host.empty() || !f.experienceId.empty())
                    out.push_back(std::move(f));
            }
            return true;
        }

        std::string FeaturedIconKey(const featured::Server& f) {
            if (!f.experienceId.empty())
                return "fs:exp:" + f.experienceId;
            return "fs:" + f.host + ":" + std::to_string(f.port);
        }

        bool LoadFeaturedLogo(ui::UiAssets& uiAssets, const featured::Server& f) {
            const std::string key = FeaturedIconKey(f);
            if (uiAssets.HasHead(key))
                return true;
            std::vector<uint8_t> bytes;
            Texture t;
            if (f.logoUrl.empty() || !file::ReadBytes(FeaturedLogoPath(f.logoUrl), bytes) ||
                !LoadTextureMemory(bytes.data(), bytes.size(), t))
                return false;
            uiAssets.SetHead(key, std::move(t));
            return true;
        }

        bool DownloadFeaturedLogo(ui::UiAssets& uiAssets, const featured::Server& f) {
            const http::Response pic = http::GetUrl(f.logoUrl, {}, 8);
            Texture t;
            if (pic.status != 200 ||
                !LoadTextureMemory(reinterpret_cast<const unsigned char*>(pic.body.data()), pic.body.size(),
                                   t))
                return false;
            const std::filesystem::path path = FeaturedLogoPath(f.logoUrl);
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
            file::Write(path, pic.body);
            uiAssets.SetHead(FeaturedIconKey(f), std::move(t));
            return true;
        }

        std::vector<ui::ServerEntry> FeaturedRows(ui::UiAssets& uiAssets,
                                                  const std::vector<featured::Server>& list) {
            std::vector<ui::ServerEntry> rows;
            for (const featured::Server& f : list) {
                ui::ServerEntry e;
                e.kind = ui::ServerEntry::Kind::Lan;
                e.name = f.name;
                const bool hasExperience = !f.experienceId.empty();
                const bool direct = !hasExperience && !f.host.empty() && f.port > 0;
                if (direct) {
                    e.address = f.host + ":" + std::to_string(f.port);
                    e.pingable = true;
                    e.note = e.address + (f.ranked ? "" : "  -  Creator");
                } else {
                    e.address = "experience:" + f.experienceId;
                    e.pingable = false;
                    e.note = !f.host.empty() && f.port > 0
                                 ? f.host + ":" + std::to_string(f.port)
                                 : (f.ranked ? "Featured Experience" : "Creator Experience");
                }
                if (f.playerCount >= 0) {
                    e.players = f.playerCount;
                    e.right = std::to_string(f.playerCount) + " online";
                } else {
                    e.right = f.ranked ? "Featured" : "Creator";
                }
                e.creator = !f.ranked;
                e.motd = f.description;
                if (uiAssets.HasHead(FeaturedIconKey(f)))
                    e.icon = FeaturedIconKey(f);
                rows.push_back(std::move(e));
            }
            return rows;
        }
        struct SharedSignaling : friendworld::Signaling {
            std::shared_ptr<friendworld::Signaling> inner;
            explicit SharedSignaling(std::shared_ptr<friendworld::Signaling> s) : inner(std::move(s)) {}
            bool Send(const std::string& to, const std::string& t, bool w, std::string& e) override {
                return inner->Send(to, t, w, e);
            }
            void SetHandler(std::function<void(const std::string&, const std::string&)> h) override {
                inner->SetHandler(std::move(h));
            }
            bool Credentials(std::vector<friendworld::IceServerInfo>& s, std::string& e) override {
                return inner->Credentials(s, e);
            }
            bool Alive() const override {
                return inner->Alive();
            }
            void Close() override {
                inner->SetHandler(nullptr);
            }
        };

        ui::ServerEntry SectionHeader(std::string name, size_t count, int sectionId) {
            ui::ServerEntry head;
            head.kind = ui::ServerEntry::Kind::Header;
            head.name = std::move(name) + " [" + std::to_string(count) + "]";
            head.realmId = sectionId;
            return head;
        }
    }

    void ServerBrowser::Ping(const std::vector<std::string>& addresses) {
        for (const std::string& address : addresses) {
            uint64_t generation;
            {
                std::lock_guard lock(pingMutex);
                PingEntry& entry = pingResults[address];
                if (entry.result.status == ui::ServerEntry::Status::Pinging)
                    continue;
                entry.result.status = ui::ServerEntry::Status::Pinging;
                generation = entry.generation = ++nextPingGeneration;
            }
            const auto finish = [this, address, generation](ui::ServerEntry result) {
                std::lock_guard lock(pingMutex);
                const auto it = pingResults.find(address);
                if (it != pingResults.end() && it->second.generation == generation)
                    it->second.result = std::move(result);
            };
            const bool accepted = tasks.Run([address, finish](StopToken stop) {
                if (stop.stop_requested())
                    return;
                ui::ServerEntry r;
                const auto start = Clock::now();
                if (java::ProtocolForTarget(address) == java::TargetProtocol::Beta173) {
                    // Protocol 14 predates the server-list status query.
                    r.motd = "Beta 1.7.3";
                    finish(std::move(r));
                    return;
                }
                if (java::IsTarget(address)) {
                    std::string host;
                    uint16_t port = 0;
                    java::Connection connection;
                    bool got = false;
                    if (java::ParseTarget(address, host, port) &&
                        connection.Open(host, port, {}, {}, true, java::VersionForTarget(address))) {
                        const auto deadline = Clock::now() + std::chrono::seconds(5);
                        while (!got && connection.GetState() != java::Connection::State::Failed &&
                               Clock::now() < deadline && !stop.stop_requested()) {
                            connection.Poll([&](uint32_t id, java::Reader& in) {
                                if (id != 0)
                                    return false;
                                json::Value data;
                                std::string why;
                                auto raw = in.String();
                                if (!in.ok || !json::Value::Parse(raw, data, why))
                                    return false;
                                if (auto v = data.Find("version")) {
                                    if (auto n = v->Find("name"))
                                        r.version = n->StringOr("");
                                }
                                if (java::VersionForTarget(address) == java::Version::Release1122) {
                                    if (auto forge = java::v1122::ReadForgeStatus(data)) {
                                        r.version += (r.version.empty() ? "" : " - ") +
                                                     std::string("Forge (") +
                                                     std::to_string(forge->mods.size()) + " mods)";
                                    }
                                }
                                if (auto v = data.Find("players")) {
                                    if (auto n = v->Find("online"))
                                        r.players =
                                            static_cast<int>(std::clamp(n->NumberOr(0), 0.0, 10000000.0));
                                    if (auto n = v->Find("max"))
                                        r.maxPlayers =
                                            static_cast<int>(std::clamp(n->NumberOr(0), 0.0, 10000000.0));
                                }
                                if (auto v = data.Find("description")) {
                                    if (v->IsString())
                                        r.motd = v->StringOrEmpty();
                                    else if (auto n = v->Find("text"))
                                        r.motd = n->StringOr("");
                                }
                                got = true;
                                return true;
                            });
                            if (!got)
                                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                        }
                    }
                    r.status = got ? ui::ServerEntry::Status::Online : ui::ServerEntry::Status::Offline;
                    r.pingMs = static_cast<int>(
                        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
                    finish(std::move(r));
                    return;
                }
                const auto target = ParseServerTarget(address);
                const auto probe = [&](SignalingRoute route) -> std::optional<nethernet::KnownServer> {
                    nethernet::KnownServer server{route, {}};
                    std::string error;
                    if (NetherNet::Ping(target->host, route, server.info, error, 3))
                        return server;
                    return std::nullopt;
                };
                const auto publish = [&](nethernet::KnownServer server, std::chrono::milliseconds elapsed) {
                    // Plain HTTP may only have been faster. A join finds out before it sends a token there.
                    if (server.route.https)
                        nethernet::RememberServer(target->host, target->signaling, server);
                    NetherNetServerInfo& info = server.info;
                    ui::ServerEntry result;
                    result.status = ui::ServerEntry::Status::Online;
                    result.pingMs = static_cast<int>(elapsed.count());
                    result.motd = str::StripFormatting(info.name);
                    result.version = std::move(info.version);
                    result.players = info.players;
                    result.maxPlayers = info.maxPlayers;
                    finish(std::move(result));
                };
                const auto cancelled = [&] {
                    return stop.stop_requested();
                };
                bool answered = false;
                if (target) {
                    const auto known = nethernet::FindKnownServer(target->host, target->signaling);
                    answered = known && ProbeServerStatus(known->route, probe, publish, cancelled);
                    if (!answered) {
                        nethernet::ForgetServer(target->host, target->signaling);
                        answered = ProbeServerStatus(target->signaling, probe, publish, cancelled);
                    }
                }
                if (!answered && !stop.stop_requested()) {
                    r.status = ui::ServerEntry::Status::Offline;
                    r.pingMs = static_cast<int>(
                        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
                    finish(std::move(r));
                }
            });
            if (!accepted)
                finish({});
        }
    }

    void ServerBrowser::JoinServer(const std::string& address) {
        if (address.empty())
            return;
        if (address.starts_with("lan:")) {
            if (address.size() > 4 && CheckLanAccount())
                JoinLan(address.substr(4), 0);
            return;
        }
        if (const std::string expId = featured::ParseExperienceTarget(address); !expId.empty()) {
            std::string label;
            {
                std::lock_guard lock(tabMutex);
                const std::string canonical = "experience:" + expId;
                for (const ui::ServerEntry& row : tabFeatured) {
                    if (row.address == canonical) {
                        label = row.name;
                        break;
                    }
                }
            }
            JoinExperience(expId, label);
            return;
        }
        if (accountEditionError) {
            auto error = accountEditionError(java::IsTarget(address));
            if (!error.empty()) {
                SetJoinMessage(error);
                return;
            }
        }
        SetJoinMessage({});
        ReleaseFriendLease();
        // Joining a selected server no longer needs background LAN discovery.
        cancelLanScan = true;
        options.server = address;
        options.Save();
        hideTitle();
        connect();
    }

    void ServerBrowser::SetJoinMessage(const std::string& text) {
        if (leaseJoining) {
            setStatusHint(text);
            return;
        }
        std::lock_guard lock(tabMutex);
        tabJoinMsg = text;
    }

    void ServerBrowser::BeginLeaseJoin(const std::string& text) {
        leaseJoining = true;
        setStatusHint(text);
        hideTitle();
    }

    void ServerBrowser::FailLeaseJoin(const std::string& text) {
        const bool loading = leaseJoining.exchange(false);
        setStatusHint({});
        {
            std::lock_guard lock(tabMutex);
            tabJoinMsg = text;
        }
        if (loading)
            leaseJoinFailed = true;
    }

    void ServerBrowser::RefreshTab(ui::ServerTab tab) {
        using T = ui::ServerTab;
        const bool microsoft = activeIsMicrosoft();
        const std::string authPath = activeAuthPath();
        if (tab == T::Lan) {
            if (lanBusy.exchange(true))
                return;
            cancelLanScan = false;
            {
                std::lock_guard lock(tabMutex);
                tabLan.clear();
                tabLanMsg = "Scanning for games on your local network";
                tabDirty = true;
            }
            tasks.Run([this] {
                std::vector<ui::ServerEntry> rows;
                std::vector<std::string> hosts;
                std::string lanError;
#ifndef __EMSCRIPTEN__
                {
                    std::shared_ptr<lan::Session> session;
                    {
                        std::lock_guard lock(lanSessionMutex);
                        if (!lanSession || !lanSession->Alive())
                            lanSession = lan::Session::Open(lanError);
                        session = lanSession;
                    }
                    if (session) {
                        for (int i = 0; i < 4 && !cancelLanScan; i++) {
                            session->Scan();
                            std::this_thread::sleep_for(std::chrono::milliseconds(400));
                        }
                        for (const lan::Host& h : session->Hosts()) {
                            ui::ServerEntry e;
                            e.kind = ui::ServerEntry::Kind::Lan;
                            e.xuid = "lan:" + std::to_string(h.networkId);
                            e.address = h.ip + ":" + std::to_string(h.port);
                            e.name = h.name.empty() ? "LAN Game" : h.name;
                            e.right = std::to_string(h.players) + "/" + std::to_string(h.maxPlayers);
                            e.motd = h.level;
                            e.version = h.version;
                            e.note = h.ip + (h.version.empty() ? "" : "  -  " + h.version);
                            hosts.push_back(h.ip);
                            rows.push_back(std::move(e));
                        }
                    } else if (!lanError.empty()) {
                        Log("lan", "discovery unavailable: {}", lanError);
                    }
                }
#endif
                {
#ifdef __EMSCRIPTEN__
                    auto discovery = http::DiscoverWebLan();
                    json::Value found;
                    std::string parseError;
                    if (discovery.status == 200 && json::Value::Parse(discovery.body, found, parseError) &&
                        found.IsArray()) {
                        for (const auto& value : found.ArrayOrEmpty()) {
                            auto host = value.StringOr("");
                            if (!host.empty() && host.size() <= 15 &&
                                host.find_first_not_of("0123456789.") == std::string::npos &&
                                hosts.size() < 512)
                                hosts.push_back(std::move(host));
                        }
                    } else {
                        lanError = discovery.error.empty() ? "Run serve.py locally with --lan-subnet"
                                                           : discovery.error;
                    }
#else
                    hosts.emplace_back("127.0.0.1");
#ifdef PERLIN_HAS_IFADDRS
                    net::ForEachInterface([&](const net::InterfaceAddress& i) {
                        if (!i.address || i.address->sa_family != AF_INET || i.loopback || !i.up)
                            return;
                        const uint32_t ip =
                            ntohl(reinterpret_cast<const sockaddr_in*>(i.address)->sin_addr.s_addr);
                        for (uint32_t last = 1; last < 255; last++) {
                            const uint32_t host = (ip & 0xFFFFFF00u) | last;
                            char text[32];
                            std::snprintf(text, sizeof text, "%u.%u.%u.%u", host >> 24, (host >> 16) & 255,
                                          (host >> 8) & 255, host & 255);
                            hosts.push_back(text);
                        }
                    });
#endif
#endif
                    std::ranges::sort(hosts);
                    hosts.erase(std::unique(hosts.begin(), hosts.end()), hosts.end());
                    std::mutex foundMutex;
                    std::atomic<size_t> next{0};
                    const auto worker = [&] {
                        for (size_t i = next++; i < hosts.size() && !cancelLanScan; i = next++) {
                            NetherNetServerInfo info;
                            std::string why;
                            if (!NetherNet::Ping(hosts[i], {kDefaultBedrockPort, 0, false}, info, why, 1))
                                continue;
                            ui::ServerEntry e;
                            e.kind = ui::ServerEntry::Kind::Lan;
                            e.address = "http://" + hosts[i] + ":19132";
                            e.name = info.name.empty() ? "LAN Game" : info.name;
                            e.right = std::to_string(info.players) + "/" + std::to_string(info.maxPlayers);
                            e.motd = info.level;
                            e.version = info.version;
                            e.note = e.address + (info.version.empty() ? "" : "  -  " + info.version);
                            std::lock_guard lock(foundMutex);
                            if (!info.name.empty() && !info.level.empty()) {
                                const std::string source = hosts[i] + ":";
                                // Prefer direct signaling when the same game also advertised over UDP.
                                std::erase_if(rows, [&](const ui::ServerEntry& row) {
                                    return row.xuid.starts_with("lan:") && row.address.starts_with(source) &&
                                           row.name == info.name && row.motd == info.level;
                                });
                            }
                            rows.push_back(std::move(e));
                        }
                    };
#ifdef __EMSCRIPTEN__
                    const size_t concurrency = std::min<size_t>(4, hosts.size());
#else
                    const size_t concurrency = std::min<size_t>(48, hosts.size());
#endif
                    if (concurrency <= 1) {
                        worker();
                    } else {
                        std::vector<std::thread> pool;
                        pool.reserve(concurrency);
                        for (size_t i = 0; i < concurrency && !cancelLanScan; i++)
                            pool.emplace_back(worker);
                        for (std::thread& t : pool)
                            t.join();
                    }
                }
                std::lock_guard lock(tabMutex);
                tabLan = std::move(rows);
                tabLanMsg = tabLan.empty() ? "No games found on your local network" +
                                                 (lanError.empty() ? std::string() : " (" + lanError + ")")
                                           : "";
                tabDirty = true;
                lanBusy = false;
            });
            return;
        }
        if (tab == T::Saved) {
            RefreshFeatured(false);
            return;
        }
        if (tab != T::Realms && tab != T::Friends)
            return;
        const bool forRealms = tab == T::Realms;
        std::atomic<bool>& busy = forRealms ? realmsBusy : friendsBusy;
        if (!microsoft) {
            std::lock_guard lock(tabMutex);
            (forRealms ? tabRealms : tabFriends).clear();
            (forRealms ? tabRealmsMsg : tabFriendsMsg) =
                std::string("Sign in with a Microsoft account to see your ") +
                (forRealms ? "Realms" : "friends");
            tabDirty = true;
            return;
        }
        if (busy.exchange(true))
            return;
        {
            std::lock_guard lock(tabMutex);
            (forRealms ? tabRealms : tabFriends).clear();
            (forRealms ? tabRealmsMsg : tabFriendsMsg) =
                forRealms ? "Loading your Realms..." : "Loading your friends...";
            tabDirty = true;
        }
        tasks.Run([this, forRealms, authPath, &busy] {
            xbox::Account acct(authPath);
            std::string error;
            std::vector<ui::ServerEntry> rows;
            const bool signedIn = acct.SignInSaved(error);
            bool ok = signedIn;
            auto friendsResult = friends::ListResult::SignInFailed;
            if (ok && forRealms) {
                std::vector<realms::Realm> list;
                ok = realms::List(acct, list, error);
                for (const realms::Realm& r : list) {
                    ui::ServerEntry e;
                    e.kind = ui::ServerEntry::Kind::Realm;
                    e.name = r.name.empty() ? "Realm" : r.name;
                    e.realmId = r.id;
                    const bool open = r.state == "OPEN" && !r.expired;
                    e.offline = !open;
                    e.right = r.expired ? "Expired" : (r.state == "OPEN" ? "Open" : "Closed");
                    e.motd = !r.owner.empty() ? "Owned by " + r.owner : (r.member ? "Invited" : "Your Realm");
                    e.note = r.motd;
                    rows.push_back(std::move(e));
                }
            } else if (ok) {
                std::vector<friends::Friend> list;
                friendsResult = friends::List(acct, list, error);
                ok = friendsResult == friends::ListResult::Success;
                {
                    std::atomic<size_t> next{0};
                    const auto fetch = [&] {
                        for (size_t i = next++; i < list.size(); i = next++) {
                            const friends::Friend& f = list[i];
                            const std::string key = "gp:" + f.xuid;
                            if (f.pictureUrl.empty() || uiAssets.HasHead(key))
                                continue;
                            const http::Response pic = http::GetUrl(
                                f.pictureUrl + (!f.pictureUrl.contains('?') ? "?w=64&h=64" : ""), {}, 8);
                            Texture t;
                            if (pic.status == 200 &&
                                LoadTextureMemory(reinterpret_cast<const unsigned char*>(pic.body.data()),
                                                  pic.body.size(), t))
                                uiAssets.SetHead(key, std::move(t));
                        }
                    };
                    std::vector<std::thread> pool;
                    pool.reserve(6);
                    for (int i = 0; i < 6; i++)
                        pool.emplace_back(fetch);
                    for (std::thread& t : pool)
                        t.join();
                }
                for (const friends::Friend& f : list) {
                    ui::ServerEntry e;
                    e.kind = ui::ServerEntry::Kind::Friend;
                    e.name = f.gamertag;
                    e.xuid = f.xuid;
                    e.hosting = f.hosting;
                    e.offline = !f.online;
                    if (uiAssets.HasHead("gp:" + f.xuid))
                        e.icon = "gp:" + f.xuid;
                    e.right = f.hosting
                                  ? "Hosting"
                                  : (f.playingMinecraft ? "In Minecraft" : (f.online ? "Online" : "Offline"));
                    e.motd = f.hosting && !f.worldName.empty() ? f.worldName : f.presence;
                    e.note = f.hosting ? std::to_string(f.players) + "/" + std::to_string(f.maxPlayers) +
                                             " players  -  click to join"
                                       : "Not hosting a world";
                    rows.push_back(std::move(e));
                }
            }
            if (!ok) {
                Log(forRealms ? "realms" : "friends", "list failed: {}", error);
                if (!signedIn)
                    error = ui::SignInFailureMessage(error);
                else if (forRealms)
                    error = ui::RealmsListFailureMessage(error);
                else
                    error = ui::FriendsFailureMessage(friendsResult, error);
            }
            std::lock_guard lock(tabMutex);
            auto& target = forRealms ? tabRealms : tabFriends;
            auto& message = forRealms ? tabRealmsMsg : tabFriendsMsg;
            target = std::move(rows);
            message =
                !ok ? error
                    : (target.empty() ? (forRealms ? "You have no Realms yet" : "Your friends list is empty")
                                      : std::string());
            tabDirty = true;
            busy = false;
        });
    }

    void ServerBrowser::RefreshFeatured(bool force) {
        (void)force;
        if (!activeIsMicrosoft()) {
            std::lock_guard lock(tabMutex);
            tabFeatured.clear();
            tabDirty = true;
            return;
        }

        if (!featuredCacheLoaded.exchange(true)) {
            std::vector<featured::Server> cached;
            if (LoadFeatured(cached) && !cached.empty()) {
                int logos = 0;
                for (const featured::Server& f : cached)
                    logos += LoadFeaturedLogo(uiAssets, f) ? 1 : 0;
                Log("featured", "{} servers ({} logos) from the cache", cached.size(), logos);
                std::lock_guard lock(tabMutex);
                tabFeatured = FeaturedRows(uiAssets, cached);
                featuredDirectFallback.clear();
                for (const featured::Server& f : cached)
                    if (!f.experienceId.empty() && !f.host.empty() && f.port > 0)
                        featuredDirectFallback[f.experienceId] = f.host + ":" + std::to_string(f.port);
                featuredPing = true;
                tabDirty = true;
            }
        }
        if (featuredBusy.exchange(true))
            return;
        const std::string authPath = activeAuthPath();
        tasks.Run([this, authPath] {
            xbox::Account acct(authPath);
            std::string error;
            std::vector<featured::Server> list;
            featured::PlayerCountsCache countsCache;
            {
                std::lock_guard lock(tabMutex);
                countsCache = featuredCountsCache;
            }
            const bool ok = acct.SignInSaved(error) && featured::List(acct, list, error, &countsCache);
            if (!ok) {
                Log("featured", "{}", error);
                featuredBusy = false;
                return;
            }
            SaveFeatured(list);
            std::vector<const featured::Server*> missing;
            for (const featured::Server& f : list)
                if (!LoadFeaturedLogo(uiAssets, f) && !f.logoUrl.empty())
                    missing.push_back(&f);
            {
                std::lock_guard lock(tabMutex);
                featuredCountsCache = std::move(countsCache);
                tabFeatured = FeaturedRows(uiAssets, list);
                featuredDirectFallback.clear();
                for (const featured::Server& f : list)
                    if (!f.experienceId.empty() && !f.host.empty() && f.port > 0)
                        featuredDirectFallback[f.experienceId] = f.host + ":" + std::to_string(f.port);
                featuredPing = true;
                tabDirty = true;
            }

            std::vector<std::future<bool>> downloads;
            for (const featured::Server* f : missing)
                downloads.push_back(std::async(std::launch::async, [&assets = uiAssets, f] {
                    return DownloadFeaturedLogo(assets, *f);
                }));
            bool fetched = false;
            for (std::future<bool>& d : downloads)
                fetched = d.get() || fetched;
            if (fetched) {
                const std::vector<ui::ServerEntry> rows = FeaturedRows(uiAssets, list);
                std::lock_guard lock(tabMutex);
                for (ui::ServerEntry& row : tabFeatured)
                    for (const ui::ServerEntry& fresh : rows)
                        if (fresh.address == row.address)
                            row.icon = fresh.icon;
                tabDirty = true;
            }
            featuredBusy = false;
        });
    }

    bool ServerBrowser::CheckBedrockAccount() {
        if (!accountEditionError)
            return true;
        const auto error = accountEditionError(false);
        if (error.empty())
            return true;
        SetJoinMessage(error);
        return false;
    }

    void ServerBrowser::AddRealm(const std::string& code) {
        if (!CheckBedrockAccount())
            return;
        if (!activeIsMicrosoft()) {
            SetJoinMessage("Sign in with a Microsoft account to add a Realm");
            return;
        }
        if (realmAddBusy.exchange(true))
            return;
        SetJoinMessage("Adding the Realm...");
        const std::string authPath = activeAuthPath();
        tasks.Run([this, code, authPath] {
            xbox::Account acct(authPath);
            std::string error;
            realms::Realm added;
            if (acct.SignInSaved(error) && realms::AcceptInvite(acct, code, added, error)) {
                SetJoinMessage("Added the Realm \"" + added.name + "\"");
                realmAddedAt = Clock::now();
                realmAddedFlag = true;
            } else {
                SetJoinMessage(error.empty() ? "Could not add the Realm" : error);
            }
            realmAddBusy = false;
        });
    }

    void ServerBrowser::JoinRealm(long long id) {
        if (!CheckBedrockAccount())
            return;
        if (!activeIsMicrosoft()) {
            SetJoinMessage("Sign in with a Microsoft account to join a Realm");
            return;
        }
        if (realmJoinBusy.exchange(true))
            return;
        BeginLeaseJoin("Finding your Realm...");
        const std::string authPath = activeAuthPath();
        tasks.Run([this, id, authPath] {
            xbox::Account acct(authPath);
            std::string error;
            realms::Address address;
            if (acct.SignInSaved(error) && realms::Join(acct, id, address, error)) {
                if (address.protocol != "DEFAULT") {
                    SetJoinMessage("Connecting to the Realm...");
                    std::shared_ptr<friendworld::Lease> lease;
                    if (friendworld::JoinRealm(acct, address.host, address.protocol, kBedrockVersion,
                                               address.host, lease, error)) {
                        lease->realmId = id;
                        std::lock_guard lock(tabMutex);
                        friendLeaseReady = std::move(lease);
                    } else {
                        FailLeaseJoin(error.empty() ? "Could not reach the Realm" : error);
                    }
                } else {
                    std::lock_guard lock(tabMutex);
                    realmJoinAddress = address.host + ":" + std::to_string(address.port);
                    realmJoinReady = true;
                }
            } else {
                FailLeaseJoin(error.empty() ? "Could not join the Realm" : error);
            }
            realmJoinBusy = false;
        });
    }

    void ServerBrowser::JoinExperience(const std::string& experienceId, const std::string& name) {
        if (!CheckBedrockAccount())
            return;
        if (!activeIsMicrosoft()) {
            SetJoinMessage("Sign in with a Microsoft account to join this server");
            return;
        }
        const std::string id = featured::NormalizeExperienceId(experienceId);
        if (id.empty()) {
            SetJoinMessage("Invalid experience ID");
            return;
        }
        if (experienceJoinBusy.exchange(true))
            return;
        const std::string label = name.empty() ? "server" : name;
        BeginLeaseJoin("Joining " + label + "...");
        const std::string authPath = activeAuthPath();
        std::string directFallback;
        {
            std::lock_guard lock(tabMutex);
            if (const auto it = featuredDirectFallback.find(id); it != featuredDirectFallback.end())
                directFallback = it->second;
        }
        if (!tasks.Run([this, id, label, authPath, directFallback] {
                xbox::Account acct(authPath);
                std::string error;
                featured::JoinAddress address;
                // Discovery and signaling belong to one join. A second service login can
                // race PlayFab or outlive the assigned endpoint.
                xbox::ServiceInfo service;
                if (acct.SignInSaved(error) && acct.ServiceSession(kBedrockVersion, service, error) &&
                    featured::JoinExperience(service, id, address, error)) {
                    const bool signaling = address.protocol == "NETHERNET_JSONRPC" ||
                                           (address.protocol == "NETHERNET" && address.host.empty() &&
                                            !address.netherNetId.empty());
                    if (signaling) {
                        SetJoinMessage("Connecting to " + label + "...");
                        std::shared_ptr<friendworld::Lease> lease;
                        const std::string worldName = !address.worldName.empty() ? address.worldName : label;
                        if (friendworld::JoinSignaledWorld(service, address.netherNetId, address.protocol,
                                                           worldName, lease, error)) {
                            lease->experienceId = id;
                            std::lock_guard lock(tabMutex);
                            friendLeaseReady = std::move(lease);
                        } else {
                            FailLeaseJoin(error.empty() ? "Could not reach " + label : error);
                        }
                    } else if (!address.host.empty() && address.port > 0) {
                        std::lock_guard lock(tabMutex);
                        realmJoinAddress = address.host + ":" + std::to_string(address.port);
                        realmJoinReady = true;
                    } else {
                        FailLeaseJoin("The server did not provide a valid connection address");
                    }
                } else if (!directFallback.empty()) {
                    Log("featured", "experience join failed for {} ({}), falling back to {}", id, error,
                        directFallback);
                    std::lock_guard lock(tabMutex);
                    realmJoinAddress = directFallback;
                    realmJoinReady = true;
                } else {
                    FailLeaseJoin(error.empty() ? "Could not join " + label : error);
                }
                experienceJoinBusy = false;
            })) {
            experienceJoinBusy = false;
            FailLeaseJoin("Could not start experience join");
        }
    }

    void ServerBrowser::JoinFriend(const ui::ServerEntry& entry) {
        if (!CheckBedrockAccount())
            return;
        if (!entry.hosting) {
            SetJoinMessage(entry.name +
                           (entry.offline ? " is offline" : " isn't hosting a world you can join"));
            return;
        }
        if (!activeIsMicrosoft()) {
            SetJoinMessage("Sign in with a Microsoft account to join a friend");
            return;
        }
        if (friendJoinBusy.exchange(true))
            return;
        BeginLeaseJoin("Joining " + entry.name + "...");
        const std::string authPath = activeAuthPath();
        const std::string xuid = entry.xuid;
        const std::string name = entry.name;
        tasks.Run([this, authPath, xuid, name] {
            xbox::Account acct(authPath);
            std::string error;
            std::shared_ptr<friendworld::Lease> lease;
            if (acct.SignInSaved(error) && friendworld::Join(
                                               acct, xuid, kBedrockVersion, lease,
                                               [this](const std::string& text) {
                                                   SetJoinMessage(text);
                                               },
                                               error)) {
                std::lock_guard lock(tabMutex);
                friendLeaseReady = std::move(lease);
            } else {
                Log("friends", "join failed: {}", error);
                FailLeaseJoin(error.empty() ? "Could not join " + name : error);
            }
            friendJoinBusy = false;
        });
    }

    void ServerBrowser::JoinLanGame(const ui::ServerEntry& entry) {
        if (!CheckLanAccount())
            return;
        const std::string_view target(entry.xuid);
        uint64_t id = 0;
        if (target.starts_with("lan:")) {
            const std::string_view number = target.substr(4);
            const auto parsed = std::from_chars(number.data(), number.data() + number.size(), id);
            if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size())
                id = 0;
        }
        if (!id) {
            SetJoinMessage("That game is no longer visible on the network");
            return;
        }
        JoinLan(entry.name, id);
    }

    bool ServerBrowser::CheckLanAccount() {
        if (!CheckBedrockAccount())
            return false;
        if (!activeIsMicrosoft()) {
            const std::string error = "Sign in with a Microsoft account to join a LAN game";
            Log("lan", "{}", error);
            SetJoinMessage(error);
            return false;
        }
        return true;
    }

    void ServerBrowser::JoinLan(const std::string& name, uint64_t id) {
        if (friendJoinBusy.exchange(true))
            return;
        BeginLeaseJoin("Finding " + name + " on the local network...");
        if (!tasks.Run([this, name, id] {
                std::string error;
                auto session = lan::Session::Open(error);
                std::optional<lan::Host> host;
                if (session) {
                    if (id) {
                        if (session->WaitFor(id, 5000))
                            host = session->FindHost(id);
                    } else {
                        const std::string gamertag = str::Lower(name);
                        for (int attempt = 0; attempt < 10 && !host; ++attempt) {
                            session->Scan();
                            std::this_thread::sleep_for(std::chrono::milliseconds(500));
                            for (const lan::Host& candidate : session->Hosts()) {
                                if (str::Lower(candidate.name) != gamertag)
                                    continue;
                                if (host) {
                                    error = "More than one LAN game matched " + name;
                                    host.reset();
                                    break;
                                }
                                host = candidate;
                            }
                            if (!error.empty())
                                break;
                        }
                    }
                }
                if (host) {
                    Log("lan", "joining {}'s world {} at {}:{} (Bedrock {})", host->name, host->level,
                        host->ip, host->port, host->version);
                    auto lease = std::make_shared<friendworld::Lease>();
                    lease->signaling = std::make_shared<SharedSignaling>(session);
                    lease->hostNetworkId = std::to_string(host->networkId);
                    lease->hostName = host->name;
                    lease->worldName = host->level;
                    lease->version = host->version;
                    lease->protocol = host->protocol;
                    lease->nonce = host->nonce;
                    lease->localNetwork = true;
                    std::lock_guard lock(tabMutex);
                    friendLeaseReady = std::move(lease);
                } else {
                    if (error.empty())
                        error = name + " is not advertising a world on the local network";
                    Log("lan", "{}", error);
                    FailLeaseJoin(error);
                }
                friendJoinBusy = false;
            })) {
            friendJoinBusy = false;
            FailLeaseJoin("Could not start LAN discovery");
        }
    }

    void ServerBrowser::ReleaseFriendLease() {
        std::shared_ptr<friendworld::Lease> lease = std::move(friendLease);
        friendLease.reset();
        if (!lease)
            return;
        tasks.Run([lease = std::move(lease)]() mutable {
            lease.reset();
        });
    }

    void ServerBrowser::Poll(ui::TitleModel& title) {
        std::string joinAddress;
        std::shared_ptr<friendworld::Lease> joinedFriend;
        {
            std::lock_guard lock(tabMutex);
            joinedFriend = std::move(friendLeaseReady);
            if (tabDirty) {
                title.featured = tabFeatured;
                title.lan = tabLan;
                title.realms = tabRealms;
            }
            if (tabDirty || !std::ranges::equal(openSections, std::span(title.friendsOpen).first<3>()))
                RebuildFriendSections(title);
            tabDirty = false;
            title.tabMessage = title.tab == ui::ServerTab::Lan      ? tabLanMsg
                               : title.tab == ui::ServerTab::Realms ? tabRealmsMsg
                                                                    : tabFriendsMsg;
            title.joinMessage = tabJoinMsg;
            if (realmJoinReady) {
                realmJoinReady = false;
                joinAddress = realmJoinAddress;
                tabJoinMsg.clear();
            }
        }
        if (joinedFriend) {
            ReleaseFriendLease();
            friendLease = std::move(joinedFriend);
            SetJoinMessage({});
            hideTitle();
            connect();
        }
        if (!joinAddress.empty())
            JoinServer(joinAddress);
        if (realmAddedFlag.exchange(false)) {
            title.page = ui::TitlePage::Servers;
            title.tab = ui::ServerTab::Realms;
            title.selected = -1;
            RefreshTab(ui::ServerTab::Realms);
        }
    }

    void ServerBrowser::RebuildFriendSections(ui::TitleModel& title) {
        static constexpr const char* kNames[3] = {"Hosting", "Online", "Offline"};
        std::copy_n(title.friendsOpen.begin(), openSections.size(), openSections.begin());
        std::vector<ui::ServerEntry> sections[3];
        for (const ui::ServerEntry& f : tabFriends)
            sections[f.hosting ? 0 : (f.offline ? 2 : 1)].push_back(f);
        title.friends.clear();
        if (tabFriends.empty())
            return;
        for (int i = 0; i < 3; i++) {
            title.friends.push_back(SectionHeader(kNames[i], sections[i].size(), i));
            if (title.friendsOpen[i])
                title.friends.insert(title.friends.end(), sections[i].begin(), sections[i].end());
        }
    }

    void ServerBrowser::PollLeaseJoin() {
        if (!leaseJoining)
            return;
        std::shared_ptr<friendworld::Lease> lease;
        std::string address;
        {
            std::lock_guard lock(tabMutex);
            lease = std::move(friendLeaseReady);
            if (realmJoinReady) {
                realmJoinReady = false;
                address = realmJoinAddress;
            }
        }
        if (lease) {
            leaseJoining = false;
            setStatusHint({});
            ReleaseFriendLease();
            friendLease = std::move(lease);
            connect();
        } else if (!address.empty()) {
            leaseJoining = false;
            setStatusHint({});
            JoinServer(address);
        }
    }

    std::string ServerBrowser::RealmAddress() const {
        std::lock_guard lock(tabMutex);
        return realmJoinAddress;
    }

    ui::ServerEntry ServerBrowser::PingResult(const std::string& address) const {
        std::lock_guard lock(pingMutex);
        const auto it = pingResults.find(address);
        return it == pingResults.end() ? ui::ServerEntry{} : it->second.result;
    }

    void ServerBrowser::ForgetPing(const std::string& address) {
        std::lock_guard lock(pingMutex);
        pingResults.erase(address);
    }
}
