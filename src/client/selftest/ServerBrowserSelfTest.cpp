#include "client/features/servers/ServerBrowser.hpp"
#include "client/selftest/Check.hpp"
#include "client/selftest/SelfTestGlobals.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/selftest/TestEnvironment.hpp"
#include "network/xbox/Featured.hpp"

#include <chrono>
#include <future>
#include <thread>

namespace {
    using namespace perlin;

    struct Rig {
        Options options;
        TaskGroup tasks;
        bool microsoft = false;
        std::function<std::string(bool)> editionError;
        std::string authPath = "/nonexistent/perlin_selftest_auth.json";
        std::vector<std::string> hints;
        int hidden = 0, connected = 0;
        servers::ServerBrowser browser{servers::ServerBrowser::Deps{options, selftest::G().uiAssets, tasks,
                                                                    [this] {
                                                                        return microsoft;
                                                                    },
                                                                    [this] {
                                                                        return authPath;
                                                                    },
                                                                    [this](const std::string& h) {
                                                                        hints.push_back(h);
                                                                    },
                                                                    [this] {
                                                                        hidden++;
                                                                    },
                                                                    [this] {
                                                                        connected++;
                                                                    },
                                                                    [this](bool isJava) {
                                                                        return editionError
                                                                                   ? editionError(isJava)
                                                                                   : std::string();
                                                                    }}};

        template <class Pred> bool WaitFor(Pred done, int timeoutMs = 8000) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            while (std::chrono::steady_clock::now() < end) {
                if (done())
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            return done();
        }
    };
}

namespace perlin::selftest {
    int ServerBrowser() {
        Checker t("server_browser_test");
        TempDataDir data;

        {
            Rig r;
            r.browser.JoinServer("");
            t.Check(r.connected == 0 && r.hidden == 0, "empty address is ignored");
            r.browser.JoinServer("play.example.net:19132");
            t.Equal(r.options.server, std::string("play.example.net:19132"), "join records the address");
            t.Equal(r.hidden, 1, "join hides the title screen");
            t.Equal(r.connected, 1, "join starts the connection");
        }
        {
            Rig r;
            ui::TitleModel title;
            r.editionError = [](bool isJava) {
                return isJava ? std::string("Java account required") : std::string();
            };
            r.browser.JoinServer("java://localhost:25565");
            r.browser.Poll(title);
            t.Check(r.hidden == 0 && r.connected == 0 && title.joinMessage == "Java account required",
                    "Bedrock selection blocks Java join before networking");
            r.editionError = [](bool isJava) {
                return isJava ? std::string() : std::string("Bedrock account required");
            };
            r.browser.JoinServer("localhost:19132");
            r.browser.Poll(title);
            t.Check(r.hidden == 0 && r.connected == 0 && title.joinMessage == "Bedrock account required",
                    "Java selection blocks Bedrock join before networking");
            r.editionError = {};
            r.browser.JoinServer("java://localhost:25565");
            t.Check(r.connected == 1 && r.hidden == 1, "compatible edition starts connection");
        }
        {
            Rig r;
            ui::TitleModel title;
            t.Check(!r.browser.LeaseJoining() && !r.browser.TakeLeaseJoinFailed(), "no lease join initially");
            r.browser.SetJoinMessage("hello");
            r.browser.Poll(title);
            t.Equal(title.joinMessage, std::string("hello"), "join message reaches the title model");
            r.browser.SetJoinMessage({});
            r.browser.Poll(title);
            t.Check(title.joinMessage.empty(), "cleared join message reaches the title model");
        }
        {
            Rig r;
            ui::TitleModel title;
            r.browser.AddRealm("CODE");
            r.browser.JoinRealm(5);
            ui::ServerEntry friendEntry{.name = "Pal", .address = "", .hosting = true};
            r.browser.JoinLanGame(friendEntry);
            r.browser.Poll(title);
            t.Check(title.joinMessage.find("Microsoft") != std::string::npos,
                    "signed-out join attempts explain the Microsoft requirement");
            t.Check(!r.browser.LeaseJoining(), "signed-out join does not start a lease join");
            t.Equal(r.connected, 0, "signed-out join never connects");
            r.browser.JoinServer("lan:Pal");
            r.browser.Poll(title);
            t.Check(title.joinMessage.find("Microsoft") != std::string::npos && !r.browser.LeaseJoining(),
                    "the command-line LAN route uses the same account checks as the browser");
        }
        {
            Rig r;
            ui::TitleModel title;
            title.tab = ui::ServerTab::Realms;
            r.browser.RefreshTab(ui::ServerTab::Realms);
            r.browser.Poll(title);
            t.Check(title.realms.empty(), "signed-out realms list is empty");
            t.Check(title.tabMessage.find("Realms") != std::string::npos, "realms tab explains sign-in");
            title.tab = ui::ServerTab::Friends;
            r.browser.RefreshTab(ui::ServerTab::Friends);
            r.browser.Poll(title);
            t.Check(title.tabMessage.find("friends") != std::string::npos, "friends tab explains sign-in");
            t.Check(title.friends.empty(), "signed-out friends list stays empty");
        }
        {
            Rig r;
            r.microsoft = true;
            ui::TitleModel title;
            for (const auto tab : {ui::ServerTab::Friends, ui::ServerTab::Realms}) {
                title.tab = tab;
                r.browser.RefreshTab(tab);
                t.Check(r.WaitFor([&] {
                    r.browser.Poll(title);
                    return title.tabMessage == "Try signing in again with your Microsoft account.";
                }),
                        "missing saved login shows a recovery message on the selected tab");
            }
        }
        {
            Rig r;
            ui::TitleModel title;
            ui::ServerEntry offlineFriend{.name = "Off", .address = "", .offline = true};
            r.browser.JoinFriend(offlineFriend);
            r.browser.Poll(title);
            t.Check(title.joinMessage == "Off is offline", "offline friend cannot be joined");
            ui::ServerEntry idleFriend{.name = "Idle", .address = ""};
            r.browser.JoinFriend(idleFriend);
            r.browser.Poll(title);
            t.Check(title.joinMessage.find("isn't hosting") != std::string::npos,
                    "idle friend explains there is nothing to join");
            t.Check(!r.browser.LeaseJoining(), "unjoinable friends never start a lease join");
        }
        {
            Rig r;
            r.microsoft = true;
            ui::TitleModel title;
            ui::ServerEntry host{.name = "Host", .address = "", .hosting = true};
            host.xuid = "123";
            r.browser.JoinFriend(host);
            t.Check(!r.hints.empty() && r.hints.front() == "Joining Host...",
                    "lease join announces progress");
            t.Equal(r.hidden, 1, "lease join hides the title screen");
            const bool failed = r.WaitFor([&] {
                return r.browser.TakeLeaseJoinFailed();
            });
            t.Check(failed, "a failing sign-in reports the lease join as failed");
            t.Check(!r.browser.LeaseJoining(), "failed lease join stops joining");
            t.Check(!r.hints.empty() && r.hints.back().empty(), "failed lease join clears the status hint");
            t.Check(!r.browser.TakeLeaseJoinFailed(), "failure flag is consumed once");
            r.browser.Poll(title);
            t.Check(!title.joinMessage.empty(), "failure reason is shown on the title screen");
            t.Equal(r.connected, 0, "failed lease join never connects");
            t.Check(!r.browser.FriendLease(), "failed lease join holds no lease");
            r.browser.PollLeaseJoin();
            t.Equal(r.connected, 0, "polling after failure does not connect");
        }
        {
            Rig r;
            r.microsoft = true;
            ui::TitleModel title;
            r.browser.SetJoinMessage("x");
            r.browser.JoinRealm(7);
            t.Check(r.WaitFor([&] {
                return r.browser.TakeLeaseJoinFailed();
            }),
                    "realm join failure is reported");
            t.Equal(r.connected, 0, "realm join failure never connects");
        }
        {
            const std::string id = "b7f5596c-e811-49ec-b318-80ff3c435d1d";
            t.Equal(featured::ParseExperienceTarget("experience:" + id), id,
                    "experience: prefix parses experience UUID");
            t.Equal(featured::ParseExperienceTarget("gathering/" + id), id,
                    "gathering/ prefix parses experience UUID");
            t.Equal(featured::ParseExperienceTarget("minecraft://joinExperience?experienceId=" + id +
                                                    "&worldId=0c57d518-f4d4-40ee-ad39-09bfab31f078"),
                    id, "minecraft://joinExperience deep link parses experience UUID");
            t.Check(
                featured::ParseExperienceTarget("experience:00000000-0000-0000-0000-000000000000").empty(),
                "nil experience UUID is rejected");
            t.Check(featured::ParseExperienceTarget("play.example.net:19132").empty(),
                    "ordinary server address is not treated as an experience target");

            const std::string blob = R"({
                "data": {
                    "Items": [
                        {
                            "ContentType": "3PP_V2.0",
                            "Title": {"NEUTRAL": "OneBlockOnline"},
                            "Description": {"en-US": "Survive on one block"},
                            "DisplayProperties": {"experienceId": "B7F5596C-E811-49EC-B318-80FF3C435D1D"},
                            "Images": [{"Tag": "Icon", "Url": "https://cdn.example.test/obo.png"}]
                        },
                        {
                            "ContentType": "3PP_V2.0",
                            "Title": {"en-US": "Featured Classic"},
                            "Description": {"en-US": "Classic partner"},
                            "DisplayProperties": {"url": "play.classic.test", "port": 19132, "rank": 20}
                        },
                        {
                            "ContentType": "3PP_V2.0",
                            "Title": {"en-US": "Pascal Experience"},
                            "DisplayProperties": {"ExperienceId": "11111111-2222-3333-4444-555555555555", "url": "legacy.example.test", "port": 19132}
                        },
                        {
                            "ContentType": "3PP_V2.0",
                            "Title": {"en-US": "Duplicate OBO"},
                            "DisplayProperties": {"experienceId": "b7f5596c-e811-49ec-b318-80ff3c435d1d"}
                        },
                        {
                            "ContentType": "3PP_V2.0",
                            "IsHidden": true,
                            "Title": {"en-US": "Hidden"},
                            "DisplayProperties": {"experienceId": "81ac183c-1d09-44a2-b0b5-78abaf8c9877"}
                        }
                    ]
                }
            })";
            std::vector<featured::Server> parsed;
            t.Check(featured::ParseDiscoveryBlob(blob, parsed), "discovery blob parses cleanly");
            t.Equal(parsed.size(), size_t{3}, "discovery keeps classic and creator entries and deduplicates");
            if (parsed.size() == 3) {
                t.Equal(parsed[0].name, std::string("Featured Classic"), "ranked server precedes creator");
                t.Check(parsed[0].ranked && parsed[0].host == "play.classic.test" && parsed[0].port == 19132,
                        "ranked server preserves host and port");
                t.Equal(parsed[1].name, std::string("OneBlockOnline"), "creator experience is preserved");
                t.Check(!parsed[1].ranked && parsed[1].host.empty() && parsed[1].experienceId == id,
                        "creator experience keeps normalized experienceId without host");
                t.Equal(parsed[2].name, std::string("Pascal Experience"), "PascalCase ExperienceId parses");
                t.Equal(parsed[2].experienceId, std::string("11111111-2222-3333-4444-555555555555"),
                        "PascalCase ExperienceId is normalized");
                t.Equal(parsed[2].host, std::string("legacy.example.test"),
                        "hybrid experience preserves fallback host");
            }

            t.Equal(featured::BuildJoinRequestBody(id), "{\"experienceId\":\"" + id + "\"}",
                    "join request body omits pingRegions when empty");
            t.Equal(featured::BuildJoinRequestBody(id, {{"EastUs", 42}, {"WestEurope", 18}}),
                    "{\"experienceId\":\"" + id + "\",\"pingRegions\":{\"EastUs\":42,\"WestEurope\":18}}",
                    "join request body serializes pingRegions when provided");
            t.Equal(featured::NormalizeNetherNetId("B7F5596CE81149ECB31880FF3C435D1D"), id,
                    "32-hex netherNetId normalizes to canonical UUID");
            t.Equal(featured::NormalizeNetherNetId("987654321"), std::string("987654321"),
                    "numeric netherNetId is preserved");

            std::map<std::string, int> counts;
            t.Check(
                featured::ParsePlayerCounts(
                    R"({"result":[{"experienceId":"B7F5596C-E811-49EC-B318-80FF3C435D1D","playerCount":412}]})",
                    counts),
                "experience player counts parse cleanly");
            t.Equal(counts[id], 412, "experience player count maps by normalized UUID");

            featured::JoinAddress addr;
            t.Check(
                featured::ParseJoinResponse(
                    R"({"result":{"networkProtocol":"NetherNet_JsonRpc","netherNetId":"987654321","destinationInfo":{"experienceName":"OneBlockOnline"}}})",
                    addr),
                "NetherNet_JsonRpc join response parses");
            t.Equal(addr.protocol, std::string("NETHERNET_JSONRPC"), "protocol is normalized uppercase");
            t.Equal(addr.netherNetId, std::string("987654321"), "netherNetId is extracted");
            t.Equal(addr.worldName, std::string("OneBlockOnline"), "destination world name is extracted");

            t.Check(
                featured::ParseJoinResponse(
                    R"({"result":{"networkProtocol":"NetherNet","ipV4Address":"203.0.113.10","port":19132}})",
                    addr),
                "NetherNet HTTP join response parses");
            t.Equal(addr.protocol, std::string("NETHERNET"), "NetherNet protocol normalized");
            t.Equal(addr.host, std::string("203.0.113.10"), "NetherNet host extracted");
            t.Equal(addr.port, uint16_t{19132}, "NetherNet port extracted");

            t.Check(
                !featured::ParseJoinResponse(R"({"result":{"networkProtocol":"NetherNet_JsonRpc"}})", addr),
                "NetherNet_JsonRpc without netherNetId is rejected");

            Rig signedOut;
            ui::TitleModel title;
            signedOut.browser.JoinServer("experience:" + id);
            signedOut.browser.Poll(title);
            t.Check(title.joinMessage.find("Microsoft") != std::string::npos &&
                        !signedOut.browser.LeaseJoining(),
                    "signed-out experience join requires Microsoft sign-in");

            Rig failing;
            failing.microsoft = true;
            failing.browser.JoinServer("experience:" + id);
            t.Check(failing.WaitFor([&] {
                return failing.browser.TakeLeaseJoinFailed();
            }),
                    "experience join failure is reported cleanly");
            t.Equal(failing.connected, 0, "failed experience join never connects");
        }
        {
            Rig r;
            const std::string address = "not a valid address";
            r.browser.Ping({address});
            const ui::ServerEntry started = r.browser.PingResult(address);
            t.Check(started.status == ui::ServerEntry::Status::Pinging ||
                        started.status == ui::ServerEntry::Status::Offline,
                    "pinging marks the entry as in flight");
            t.Check(r.WaitFor([&] {
                return r.browser.PingResult(address).status == ui::ServerEntry::Status::Offline;
            }),
                    "an unparseable address ends offline");
            r.browser.ForgetPing(address);
            t.Check(r.browser.PingResult(address).status == ui::ServerEntry::Status::Unknown,
                    "forgetting a ping resets it");
            t.Check(r.browser.PingResult("never.pinged").status == ui::ServerEntry::Status::Unknown,
                    "unknown address has no result");
            r.browser.Ping({address, address});
            t.Check(r.WaitFor([&] {
                return r.browser.PingResult(address).status == ui::ServerEntry::Status::Offline;
            }),
                    "duplicate addresses in one ping settle");
        }
        {
            Rig r;
            std::promise<void> release;
            const auto unblocked = release.get_future().share();
            for (int i = 0; i < 6; ++i)
                r.tasks.Run([unblocked] {
                    unblocked.wait();
                });
            const std::string address = "not a valid deleted address";
            r.browser.Ping({address, address});
            const bool queued = r.browser.PingResult(address).status == ui::ServerEntry::Status::Pinging;
            r.browser.ForgetPing(address);
            release.set_value();
            r.tasks.WaitIdle();
            t.Check(queued, "server status probes run on the I/O lane");
            t.Check(r.browser.PingResult(address).status == ui::ServerEntry::Status::Unknown,
                    "an obsolete probe cannot restore a deleted server's status");
        }
        {
            Rig r;
            ui::TitleModel title;
            title.tab = ui::ServerTab::Lan;
            r.browser.RefreshTab(ui::ServerTab::Lan);
            r.browser.Poll(title);
            t.Check(title.tabMessage.find("Scanning") != std::string::npos, "lan refresh announces scanning");
            const bool settled = r.WaitFor(
                [&] {
                    r.browser.Poll(title);
                    return title.tabMessage.find("Scanning") == std::string::npos;
                },
                30000);
            t.Check(settled, "lan scan completes and replaces the scanning message");
            if (settled) {
                if (title.lan.empty())
                    t.Check(title.tabMessage.starts_with("No games found on your local network"),
                            "empty LAN scan reports no games");
                else
                    t.Check(title.tabMessage.empty(), "successful LAN scan clears its status message");
            }
        }
        return t.Finish();
    }
}
