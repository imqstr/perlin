#include "AccountFixture.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace perlin::auth_test {
    TEST(AccountLifecycle, SisuReuseAcrossStartups) {
        Rig rig("reuse");
        std::string err;
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
        }
        EXPECT_EQ(rig.mock.refreshes, 1);
        EXPECT_EQ(rig.mock.deviceAuths, 1);
        EXPECT_EQ(rig.mock.sisuCalls, 1);
        EXPECT_EQ(rig.mock.xstsCalls, 3);
        auto disk = rig.Disk();
        ASSERT_TRUE(disk);
        EXPECT_EQ(disk->root()["version"].integer(0), 2);
        if (disk) {
            const json::View root = disk->root();
            EXPECT_EQ(root["sisu"]["title"]["token"].str().rfind("title-token#", 0), 0);
            EXPECT_EQ(root["sisu"]["user"]["token"].str().rfind("user-token-A#", 0), 0);
            EXPECT_EQ(root["sisu"]["acquiredAt"].integer(0), kBase);
            EXPECT_EQ(root["sisu"]["deviceBinding"].str().size(), 64);
            EXPECT_EQ(root["xsts"][kPlayFabParty]["token"].str().rfind("xsts-playfab#", 0), 0);
            EXPECT_EQ(root["xsts"][kMultiplayerParty]["uhs"].str(), "uhsA");
            EXPECT_EQ(root["xsts"][kLiveParty]["gtg"].str(), "MockGamer");
            EXPECT_FALSE(root["xsts"].contains("rp://playfabapi.com/"));
            EXPECT_EQ(root["refreshToken"].str(), "refresh-A");
            EXPECT_FALSE(root.contains("msaAccess"));
        }
        for (int launch = 0; launch < 3; launch++) {
            rig.Advance(600);
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
        }
        EXPECT_EQ(rig.mock.refreshes, 1);
        EXPECT_EQ(rig.mock.deviceAuths, 1);
        EXPECT_EQ(rig.mock.sisuCalls, 1);
        EXPECT_EQ(rig.mock.xstsCalls, 3);
        EXPECT_EQ(rig.mock.Count("/20ca2.playfabapi.com/Client/LoginWithXbox"), 4);
    }

    TEST(AccountLifecycle, ExpiryPolicy) {
        Rig rig("policy");
        std::string err;
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
        }
        rig.Advance(13 * 86400);
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
            EXPECT_EQ(rig.mock.sisuCalls, 1);
            EXPECT_EQ(rig.mock.refreshes, 1);
            EXPECT_EQ(rig.mock.xstsCalls, 6);
            auto snap = store->Current();
            EXPECT_EQ(snap->data.sisu.acquiredAt, kBase);
            EXPECT_EQ(snap->data.xsts.at(kPlayFabParty).token.rfind("xsts-playfab#", 0), 0);
            EXPECT_EQ(snap->data.xsts.at(kPlayFabParty).notAfter, kBase + 13 * 86400 + 86400);
        }
        rig.Advance(86400 + 1);
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
            EXPECT_EQ(rig.mock.sisuCalls, 2);
            EXPECT_EQ(rig.mock.refreshes, 2);
            EXPECT_EQ(rig.mock.deviceAuths, 1);
            auto snap = store->Current();
            EXPECT_EQ(snap->data.sisu.acquiredAt, rig.clock->NowSec());
            EXPECT_TRUE(snap->data.sisu.title.token.ends_with("#2"));
        }

        Rig early("earlyexpiry");
        early.mock.sisuLifetime = 2 * 86400;
        {
            auto store = early.Launch();
            EXPECT_TRUE(early.Startup(store, err));
            EXPECT_EQ(store->Current()->data.sisu.title.notAfter, kBase + 2 * 86400);
        }
        early.Advance(2 * 86400 - 30);
        {
            auto store = early.Launch();
            EXPECT_TRUE(early.Startup(store, err));
            EXPECT_EQ(early.mock.sisuCalls, 2);
            EXPECT_EQ(store->Current()->data.sisu.acquiredAt, early.clock->NowSec());
        }

        Rig device("deviceexpiry");
        device.mock.deviceLifetime = 3 * 86400;
        {
            auto store = device.Launch();
            EXPECT_TRUE(device.Startup(store, err));
        }
        device.Advance(3 * 86400);
        {
            auto store = device.Launch();
            EXPECT_TRUE(device.Startup(store, err));
            EXPECT_EQ(device.mock.deviceAuths, 2);
            EXPECT_EQ(device.mock.sisuCalls, 2);
        }

        auth::Persisted p;
        p.deviceToken = "d";
        p.deviceNotAfter = kBase + 1000;
        EXPECT_TRUE(auth::policy::DeviceUsable(p, kBase + 939));
        EXPECT_FALSE(auth::policy::DeviceUsable(p, kBase + 940));
        p.sisu.title = {"t", "", "", "", kBase + 40 * 86400};
        p.sisu.user = {"u", "", "", "", kBase + 40 * 86400};
        p.sisu.acquiredAt = kBase;
        p.sisu.deviceBinding = auth::policy::Fingerprint("d");
        EXPECT_TRUE(auth::policy::SisuUsable(p, kBase + 14 * 86400 - 1, kBase));
        EXPECT_FALSE(auth::policy::SisuUsable(p, kBase + 14 * 86400, kBase));
        EXPECT_FALSE(auth::policy::SisuUsable(p, kBase - 3600, kBase));
        p.sisu.deviceBinding = "other";
        EXPECT_FALSE(auth::policy::SisuUsable(p, kBase, kBase));
    }

    TEST(AccountLifecycle, RejectionRecovery) {
        Rig rig("reject");
        std::string err;
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
        }
        rig.Advance(86400 + 5);
        rig.mock.minTitleGeneration = 2;
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
            EXPECT_EQ(rig.mock.sisuCalls, 2);
            EXPECT_TRUE(store->Current()->data.sisu.title.token.ends_with("#2"));
            EXPECT_EQ(store->Current()->data.xsts.size(), 3);
        }
        auto disk = rig.Disk();
        ASSERT_TRUE(disk);
        EXPECT_TRUE(disk->root()["sisu"]["title"]["token"].str().ends_with("#2"));
        {
            auto store = rig.Launch();
            rig.Advance(1);
            xbox::Account account(store);
            std::string header, xuid;
            EXPECT_TRUE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, err));
            const int before = rig.mock.xstsCalls;
            account.Invalidate(kMultiplayerParty);
            EXPECT_EQ(store->Current()->data.xsts.count(kMultiplayerParty), 0);
            EXPECT_EQ(store->Current()->data.xsts.count(kPlayFabParty), 1);
            std::string again;
            EXPECT_TRUE(account.AuthorizationHeader(kMultiplayerParty, again, xuid, err));
            EXPECT_EQ(rig.mock.xstsCalls, before + 1);
            EXPECT_NE(again, header);
        }
        Rig refused("refused");
        {
            auto store = refused.Launch();
            EXPECT_TRUE(refused.Startup(store, err));
        }
        refused.mock.xstsLifetime = 86400;
        refused.Advance(86400 + 5);
        refused.mock.minTitleGeneration = 99;
        {
            auto store = refused.Launch();
            EXPECT_FALSE(refused.Startup(store, err));
            EXPECT_GE(refused.mock.sisuCalls, 2);
            EXPECT_LE(refused.mock.sisuCalls, 4);
            EXPECT_FALSE(err.empty());
        }
    }

    TEST(AccountLifecycle, RelyingPartiesAndOrder) {
        Rig rig("order");
        std::string err;
        {
            auto store = rig.Launch();
            xbox::Account account(store);
            xbox::Credentials creds;
            EXPECT_TRUE(account.SignInSaved(err));
            EXPECT_TRUE(account.LoginMinecraft(rig.id.PublicKeyB64(), "1.26.52", creds, err));
            EXPECT_TRUE(account.LoginMinecraft(rig.id.PublicKeyB64(), "1.26.52", creds, err));
            std::string gamertag;
            EXPECT_TRUE(account.FetchGamertag(gamertag, err));
            EXPECT_EQ(gamertag, "MockGamer");
        }
        const auto log = rig.mock.Log();
        auto first = [&](const std::string& path) {
            return static_cast<int>(std::find(log.begin(), log.end(), path) - log.begin());
        };
        EXPECT_TRUE(first("/login.live.com/oauth20_token.srf") <
                        first("/device.auth.xboxlive.com/device/authenticate") ||
                    first("/device.auth.xboxlive.com/device/authenticate") <
                        first("/sisu.xboxlive.com/authorize"));
        EXPECT_LT(first("/device.auth.xboxlive.com/device/authenticate"),
                  first("/sisu.xboxlive.com/authorize"));
        EXPECT_LT(first("/login.live.com/oauth20_token.srf"), first("/sisu.xboxlive.com/authorize"));
        EXPECT_LT(first("/sisu.xboxlive.com/authorize"), first("/xsts.auth.xboxlive.com/xsts/authorize"));
        EXPECT_LT(first("/xsts.auth.xboxlive.com/xsts/authorize"),
                  first("/20ca2.playfabapi.com/Client/LoginWithXbox"));
        EXPECT_LT(first("/20ca2.playfabapi.com/Client/LoginWithXbox"),
                  first("/authorization.franchise.minecraft-services.net/api/v1.0/session/start"));
        EXPECT_EQ(rig.mock.Count("/sisu.xboxlive.com/authorize"), 1);
        EXPECT_EQ(rig.mock.Count("/title.mgt.xboxlive.com/titles/default/endpoints"), 1);
        EXPECT_EQ(rig.mock.Count("/xsts.auth.xboxlive.com/xsts/authorize"), 3);
        auto parties = rig.mock.Parties();
        std::sort(parties.begin(), parties.end());
        std::vector<std::string> expected{kLiveParty, kPlayFabParty, kMultiplayerParty};
        std::sort(expected.begin(), expected.end());
        EXPECT_EQ(parties, expected);
        EXPECT_EQ(rig.mock.PartyCount("rp://playfabapi.com/"), 0);

        Rig fallback("nsalfail");
        fallback.mock.nsalFails = true;
        {
            auto store = fallback.Launch();
            EXPECT_TRUE(fallback.Startup(store, err));
        }
        EXPECT_EQ(fallback.mock.PartyCount(kPlayFabParty), 1);
        EXPECT_EQ(fallback.mock.PartyCount("rp://playfabapi.com/"), 0);
        EXPECT_EQ(fallback.mock.Count("/title.mgt.xboxlive.com/titles/default/endpoints"), 1);
    }

    TEST(AccountLifecycle, ConcurrentCallers) {
        Rig rig("concurrent", R"({"refreshToken":"refresh-A"})");
        rig.mock.sisuDelayMs = 120;
        rig.mock.xstsDelayMs = 80;
        auto store = rig.Launch();
        constexpr int kThreads = 12;
        std::vector<std::thread> threads;
        std::vector<std::string> headers(kThreads);
        std::atomic<int> okCount{0};
        std::atomic<bool> go{false};
        for (int i = 0; i < kThreads; i++)
            threads.emplace_back([&, i] {
                xbox::Account account(store);
                while (!go)
                    std::this_thread::yield();
                std::string header, xuid, err;
                const char* party = i % 3 == 0 ? kPlayFabParty : i % 3 == 1 ? kMultiplayerParty : kLiveParty;
                if (account.AuthorizationHeader(party, header, xuid, err)) {
                    headers[static_cast<size_t>(i)] = header;
                    okCount++;
                }
            });
        go = true;
        for (auto& t : threads)
            t.join();
        EXPECT_EQ(okCount, kThreads);
        EXPECT_EQ(rig.mock.refreshes, 1);
        EXPECT_EQ(rig.mock.deviceAuths, 1);
        EXPECT_EQ(rig.mock.sisuCalls, 1);
        EXPECT_EQ(rig.mock.xstsCalls, 3);
        for (int i = 3; i < kThreads; i++)
            EXPECT_EQ(headers[static_cast<size_t>(i)], headers[static_cast<size_t>(i % 3)]);
        EXPECT_THAT(headers[0], testing::HasSubstr("xsts-playfab"));
        EXPECT_THAT(headers[1], testing::HasSubstr("xsts-multiplayer"));
        EXPECT_THAT(headers[2], testing::HasSubstr("xsts-xbl"));
    }

    TEST(AccountLifecycle, MultipleAccounts) {
        Rig rig("multi", "");
        const std::string a = (rig.dir / "a.json").string();
        const std::string b = (rig.dir / "b.json").string();
        {
            std::ofstream(a) << R"({"refreshToken":"refresh-A"})";
            std::ofstream(b) << R"({"refreshToken":"refresh-B"})";
        }
        auto storeA = auth::TokenStore::Open(a);
        auto storeB = auth::TokenStore::Open(b);
        EXPECT_NE(storeA, storeB);
        EXPECT_EQ(auth::TokenStore::Open(a), storeA);
        std::string headerA, headerB, headerA2, xuid, errA, errB;
        bool okA = false, okB = false;
        std::thread ta([&] {
            xbox::Account account(storeA);
            okA = account.AuthorizationHeader(kMultiplayerParty, headerA, xuid, errA);
        });
        std::thread tb([&] {
            xbox::Account account(storeB);
            std::string x;
            okB = account.AuthorizationHeader(kMultiplayerParty, headerB, x, errB);
        });
        ta.join();
        tb.join();
        EXPECT_TRUE(okA);
        EXPECT_TRUE(okB);
        EXPECT_THAT(headerA, testing::HasSubstr("x=uhsA;"));
        EXPECT_THAT(headerB, testing::HasSubstr("x=uhsB;"));
        EXPECT_EQ(storeA->Current()->data.refreshToken, "refresh-A");
        EXPECT_EQ(storeB->Current()->data.refreshToken, "refresh-B");
        EXPECT_NE(storeA->Current()->data.deviceId, storeB->Current()->data.deviceId);
        EXPECT_NE(storeA->Current()->data.proofKeyPem, storeB->Current()->data.proofKeyPem);
        EXPECT_EQ(storeA->Current()->data.sisu.user.token.find("user-token-A"), 0);
        EXPECT_EQ(storeB->Current()->data.sisu.user.token.find("user-token-B"), 0);
        const bool plainStore = storeB->VaultName() == "private file";
        const auto diskB = rig.Disk(b);
        EXPECT_TRUE(std::filesystem::exists(b));
        EXPECT_TRUE(!plainStore || diskB.has_value());
        xbox::Account::SignOut(a);
        EXPECT_FALSE(std::filesystem::exists(a));
        EXPECT_TRUE(storeA->Current()->data.refreshToken.empty());
        EXPECT_EQ(storeB->Current()->data.sisu.user.token.find("user-token-B"), 0);
        EXPECT_TRUE(std::filesystem::exists(b));
        EXPECT_TRUE(!plainStore || (rig.Disk(b) && rig.Disk(b)->root()["refreshToken"].str() == "refresh-B"));
    }

    TEST(AccountLifecycle, FailedRefreshKeepsState) {
        Rig rig("failed");
        std::string err;
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
        }
        const std::string before = file::Read(rig.path);
        const int64_t revision = rig.Disk()->root()["revision"].integer(0);
        rig.Advance(86400 + 10);
        rig.mock.xstsStatusOverride = 500;
        {
            auto store = rig.Launch();
            xbox::Account account(store);
            std::string header, xuid;
            EXPECT_FALSE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, err));
            EXPECT_FALSE(err.empty());
            EXPECT_TRUE(store->Current()->data.sisu.title.token.ends_with("#1"));
            EXPECT_EQ(store->Current()->data.xsts.count(kMultiplayerParty), 1);
        }
        EXPECT_EQ(file::Read(rig.path), before);
        EXPECT_EQ(rig.Disk()->root()["revision"].integer(0), revision);
        rig.mock.xstsStatusOverride = 0;
        {
            auto store = rig.Launch();
            xbox::Account account(store);
            std::string header, xuid;
            EXPECT_TRUE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, err));
        }

        Rig msa("failedmsa");
        msa.mock.refreshStatusOverride = 503;
        {
            auto store = msa.Launch();
            xbox::Account account(store);
            EXPECT_FALSE(account.SignInSaved(err));
            EXPECT_TRUE(account.HasSavedLogin());
            EXPECT_EQ(store->Current()->data.refreshToken, "refresh-A");
        }
        EXPECT_EQ(msa.Disk()->root()["refreshToken"].str(), "refresh-A");

        Rig rotate("rotate");
        rotate.mock.refreshRotation = 1;
        {
            auto store = rotate.Launch();
            EXPECT_TRUE(rotate.Startup(store, err));
            EXPECT_EQ(store->Current()->data.refreshToken, "refresh-A.1");
        }
        EXPECT_EQ(rotate.Disk()->root()["refreshToken"].str(), "refresh-A.1");
    }

    TEST(AccountLifecycle, CorruptCaches) {
        namespace fs = std::filesystem;
        const std::string good = R"({"version":2,"revision":3,"refreshToken":"refresh-A","deviceId":"{id}"})";
        struct Case {
            const char* name;
            std::string content;
            bool corrupt;
            bool login;
        };
        const std::vector<Case> cases = {
            {"garbage", "{not json at all", true, false},
            {"truncated", good.substr(0, good.size() / 2), true, false},
            {"empty", "", true, false},
            {"binary", std::string("\x00\x01\x02\xff\xfe", 5), true, false},
            {"wrongtypes", R"({"version":"two","refreshToken":5})", true, false},
            {"newer", R"({"version":99,"refreshToken":"refresh-A"})", false, false},
            {"legacy", R"({"refreshToken":"refresh-A","deviceId":"{x}","minecraftDeviceId":"m"})", false,
             true},
            {"current", good, false, true},
        };
        for (const Case& c : cases) {
            Rig rig((std::string("corrupt_") + c.name).c_str(), c.content);
            if (c.content.empty())
                std::ofstream(rig.path).close();
            {
                std::ofstream leftover(rig.path + ".tmp.1.1");
                leftover << "partial";
            }
            auto store = rig.Launch();
            xbox::Account account(store);
            EXPECT_EQ(account.HasSavedLogin(), c.login);
            EXPECT_EQ(fs::exists(rig.path + ".corrupt"), c.corrupt) << c.name;
            EXPECT_EQ(fs::exists(rig.path), !c.corrupt);
            store->Publish([](auth::State& s) {
                s.data.minecraftDeviceId = "published";
            });
            auto disk = rig.Disk();
            ASSERT_TRUE(disk);
            EXPECT_EQ(disk->root()["version"].integer(0), 2);
            ASSERT_TRUE(disk);
            EXPECT_EQ(disk->root()["minecraftDeviceId"].str(), "published");
            ASSERT_TRUE(disk);
            EXPECT_EQ((disk->root()["refreshToken"].str() == "refresh-A"), c.login);
        }
        Rig missing("corrupt_missing", "");
        auto store = missing.Launch();
        EXPECT_FALSE(xbox::Account(store).HasSavedLogin());
        EXPECT_FALSE(fs::exists(missing.path));
    }

    TEST(AccountLifecycle, AtomicPublication) {
        Rig rig("atomic", "");
        auto store = rig.Launch();
        store->Publish([](auth::State& s) {
            s.data.refreshToken = std::string(60000, 'a') + "seed";
            for (int k = 0; k < 4; k++)
                s.data.xsts["rp" + std::to_string(k)] = {"seed", "u", "", "", 1};
        });
        std::atomic<bool> stop{false};
        std::atomic<int> reads{0};
        std::thread reader([&] {
            while (!stop) {
                std::string text;
                if (!file::Read(rig.path, text))
                    continue;
                reads++;
                auto parsed = json::Read<auth::Persisted>(text);
                ASSERT_TRUE(parsed);
                EXPECT_EQ(parsed->version, 2);
                EXPECT_FALSE(parsed->refreshToken.empty());
                EXPECT_EQ(parsed->xsts.size(), 4);
                EXPECT_GE(parsed->refreshToken.size(), 60000);
            }
        });
        for (int i = 0; i < 150; i++)
            store->Publish([i](auth::State& s) {
                s.data.refreshToken = std::string(60000, 'a') + std::to_string(i);
                for (int k = 0; k < 4; k++)
                    s.data.xsts["rp" + std::to_string(k)] = {"token" + std::to_string(i), "u", "", "", 1};
            });
        stop = true;
        reader.join();
        EXPECT_GT(reads, 0);
        EXPECT_EQ(store->Current()->data.revision, 151);
        EXPECT_EQ(rig.Disk()->root()["revision"].integer(0), 151);
        int tmpFiles = 0;
        for (const auto& e : std::filesystem::directory_iterator(rig.dir))
            if (e.path().filename().string().find(".tmp.") != std::string::npos)
                tmpFiles++;
        EXPECT_EQ(tmpFiles, 0);
#ifndef _WIN32
        struct stat st{};
        EXPECT_EQ(stat(rig.path.c_str(), &st), 0);
        EXPECT_EQ((st.st_mode & 0777), 0600);
#endif

        const std::string nested = (rig.dir / "fresh" / "dir" / "auth.json").string();
        auto other = rig.Launch(nested);
        other->Publish([](auth::State& s) {
            s.data.refreshToken = "x";
        });
        EXPECT_TRUE(std::filesystem::exists(nested));
#ifndef _WIN32
        EXPECT_EQ(stat((rig.dir / "fresh").c_str(), &st), 0);
        EXPECT_EQ((st.st_mode & 0777), 0700);
#endif

        auto a = rig.Launch(nested);
        auto b = rig.Launch(nested);
        std::thread ta([&] {
            for (int i = 0; i < 40; i++)
                a->Publish([](auth::State& s) {
                    s.data.xsts["a"] = {"a", "u", "", "", 1};
                });
        });
        std::thread tb([&] {
            for (int i = 0; i < 40; i++)
                b->Publish([](auth::State& s) {
                    s.data.xsts["b"] = {"b", "u", "", "", 1};
                });
        });
        ta.join();
        tb.join();
        auto merged = rig.Disk(nested);
        ASSERT_TRUE(merged);
        EXPECT_TRUE(merged->root()["xsts"].contains("a"));
        EXPECT_TRUE(merged->root()["xsts"].contains("b"));
        ASSERT_TRUE(merged);
        EXPECT_EQ(merged->root()["revision"].integer(0), 81);
    }

    TEST(AccountLifecycle, SimultaneousInstances) {
        Rig rig("processes");
        rig.mock.sisuDelayMs = 200;
        auto one = rig.Launch();
        auto two = rig.Launch();
        std::string e1, e2, header1, header2, xuid;
        bool ok1 = false, ok2 = false;
        std::thread t1([&] {
            xbox::Account account(one);
            ok1 = account.AuthorizationHeader(kMultiplayerParty, header1, xuid, e1);
        });
        std::thread t2([&] {
            xbox::Account account(two);
            std::string x;
            ok2 = account.AuthorizationHeader(kMultiplayerParty, header2, x, e2);
        });
        t1.join();
        t2.join();
        EXPECT_TRUE(ok1);
        EXPECT_TRUE(ok2);
        EXPECT_EQ(rig.mock.sisuCalls, 1);
        EXPECT_EQ(rig.mock.deviceAuths, 1);
        EXPECT_EQ(rig.mock.refreshes, 1);
        EXPECT_GE(rig.mock.xstsCalls, 1);
        EXPECT_LE(rig.mock.xstsCalls, 2);
        EXPECT_EQ(one->LockTimeouts(), 0);
        EXPECT_EQ(two->LockTimeouts(), 0);
        auto third = rig.Launch();
        xbox::Account account(third);
        std::string header;
        EXPECT_TRUE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, e1));
        EXPECT_EQ(rig.mock.sisuCalls, 1);
        EXPECT_EQ(rig.mock.deviceAuths, 1);

#ifndef _WIN32
        Rig held("heldlock");
        const int fd = open((held.path + ".lock").c_str(), O_RDWR | O_CREAT, 0600);
        EXPECT_GE(fd, 0);
        EXPECT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);
        {
            auto store = held.Launch({}, 300);
            xbox::Account stuck(store);
            const auto begin = std::chrono::steady_clock::now();
            std::string err, h, x;
            EXPECT_FALSE(stuck.AuthorizationHeader(kMultiplayerParty, h, x, err));
            const auto elapsed = std::chrono::steady_clock::now() - begin;
            EXPECT_GE(elapsed, std::chrono::milliseconds(300));
            EXPECT_LT(elapsed, std::chrono::seconds(10));
            EXPECT_GE(store->LockTimeouts(), 1);
            EXPECT_FALSE(err.empty());
            EXPECT_EQ(held.mock.refreshes, 0);
            EXPECT_EQ(held.mock.sisuCalls, 0);
            EXPECT_EQ(held.mock.deviceAuths, 0);
            EXPECT_EQ(held.mock.xstsCalls, 0);
            flock(fd, LOCK_UN);
            EXPECT_TRUE(stuck.AuthorizationHeader(kMultiplayerParty, h, x, err));
            EXPECT_EQ(held.mock.sisuCalls, 1);
        }
        close(fd);
        Rig stale("stalelock");
        {
            std::ofstream(stale.path + ".lock") << "left behind by a crashed process";
            auto store = stale.Launch({}, 300);
            xbox::Account account2(store);
            std::string err, h, x;
            EXPECT_TRUE(account2.AuthorizationHeader(kMultiplayerParty, h, x, err));
            EXPECT_EQ(store->LockTimeouts(), 0);
        }
#endif
    }

    TEST(AccountLifecycle, CancellationAndShutdown) {
        Rig rig("cancel");
        rig.mock.sisuDelayMs = 1200;
        auto store = rig.Launch();
        xbox::Account leader(store);
        xbox::Account waiter(store);
        xbox::Account blocked(store);
        std::string leaderHeader, leaderErr, xuid;
        bool leaderOk = false;
        std::thread lt([&] {
            leaderOk = leader.AuthorizationHeader(kMultiplayerParty, leaderHeader, xuid, leaderErr);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(250));

        std::string waitErr, blockedErr;
        bool waitOk = true, blockedOk = true;
        std::chrono::steady_clock::duration waitTime{}, blockedTime{};
        std::thread wt([&] {
            const auto begin = std::chrono::steady_clock::now();
            std::string h, x;
            waitOk = waiter.AuthorizationHeader(kMultiplayerParty, h, x, waitErr);
            waitTime = std::chrono::steady_clock::now() - begin;
        });
        std::thread bt([&] {
            const auto begin = std::chrono::steady_clock::now();
            std::string h, x;
            blockedOk = blocked.AuthorizationHeader(kPlayFabParty, h, x, blockedErr);
            blockedTime = std::chrono::steady_clock::now() - begin;
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        waiter.Cancel();
        wt.join();
        EXPECT_FALSE(waitOk);
        EXPECT_EQ(waitErr, "cancelled");
        EXPECT_LT(waitTime, std::chrono::milliseconds(900));
        store->Shutdown();
        bt.join();
        EXPECT_FALSE(blockedOk);
        EXPECT_EQ(blockedErr, "cancelled");
        EXPECT_LT(blockedTime, std::chrono::milliseconds(1100));
        lt.join();
        EXPECT_TRUE(leaderOk);
        std::string err, h, x;
        xbox::Account after(store);
        after.AuthorizationHeader(kLiveParty, h, x, err);
        EXPECT_EQ(rig.mock.sisuCalls, 1);
    }

    TEST(AccountLifecycle, PlayFabRelyingPartyIsPinned) {
        EXPECT_EQ(std::string(xbox::rp::kPlayFab), "http://playfab.xboxlive.com/");
        EXPECT_TRUE(xbox::rp::IsRejected("rp://playfabapi.com/"));
        EXPECT_FALSE(xbox::rp::IsRejected(xbox::rp::kPlayFab));
        EXPECT_EQ(xbox::rp::ForPlayFab(""), xbox::rp::kPlayFab);
        EXPECT_EQ(xbox::rp::ForPlayFab("rp://playfabapi.com/"), xbox::rp::kPlayFab);
        EXPECT_EQ(xbox::rp::ForPlayFab("http://playfab.xboxlive.com/"), xbox::rp::kPlayFab);

        Rig rig("rpwrong");
        rig.mock.nsalWrongPlayFab = true;
        std::string err;
        {
            auto store = rig.Launch();
            EXPECT_TRUE(rig.Startup(store, err));
        }
        EXPECT_EQ(rig.mock.PartyCount("rp://playfabapi.com/"), 0);
        EXPECT_EQ(rig.mock.PartyCount(kPlayFabParty), 1);
        const auto disk = rig.Disk();
        ASSERT_TRUE(disk);
        EXPECT_FALSE(disk->root()["xsts"].contains("rp://playfabapi.com/"));
    }

    TEST(AccountLifecycle, XstsIssuedOncePerRelyingPartyAcrossProcesses) {
        Rig rig("xstsonce");
        std::string err, header, xuid;
        {
            auto warm = rig.Launch();
            xbox::Account account(warm);
            EXPECT_TRUE(account.AuthorizationHeader(kLiveParty, header, xuid, err));
        }
        const int sisuBefore = rig.mock.sisuCalls;
        const int xstsBefore = rig.mock.xstsCalls;
        rig.mock.xstsDelayMs = 250;
        auto one = rig.Launch();
        auto two = rig.Launch();
        auto three = rig.Launch();
        std::vector<std::thread> threads;
        std::atomic<int> ok{0};
        for (auto& store : {one, two, three})
            threads.emplace_back([&, store] {
                xbox::Account account(store);
                std::string h, x, e;
                if (account.AuthorizationHeader(kMultiplayerParty, h, x, e) &&
                    h.find("x=uhsA;") != std::string::npos)
                    ok++;
            });
        for (auto& t : threads)
            t.join();
        EXPECT_EQ(ok, 3);
        EXPECT_EQ(rig.mock.xstsCalls - xstsBefore, 1);
        EXPECT_EQ(rig.mock.sisuCalls, sisuBefore);
        EXPECT_EQ(rig.mock.PartyCount(kMultiplayerParty), 1);
        auto late = rig.Launch();
        xbox::Account account(late);
        EXPECT_TRUE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, err));
        EXPECT_EQ(rig.mock.xstsCalls - xstsBefore, 1);
    }

    TEST(AccountLifecycle, DifferentRelyingPartiesRefreshIndependently) {
        Rig rig("xstsparallel");
        std::string err, header, xuid;
        {
            auto warm = rig.Launch();
            xbox::Account account(warm);
            EXPECT_TRUE(account.AuthorizationHeader(kLiveParty, header, xuid, err));
        }
        const int before = rig.mock.xstsCalls;
        rig.mock.xstsDelayMs = 400;
        auto one = rig.Launch();
        auto two = rig.Launch();
        const auto begin = std::chrono::steady_clock::now();
        bool ok1 = false, ok2 = false;
        std::thread t1([&] {
            xbox::Account account(one);
            std::string h, x, e;
            ok1 = account.AuthorizationHeader(kMultiplayerParty, h, x, e);
        });
        std::thread t2([&] {
            xbox::Account account(two);
            std::string h, x, e;
            ok2 = account.AuthorizationHeader(kPlayFabParty, h, x, e);
        });
        t1.join();
        t2.join();
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin);
        EXPECT_TRUE(ok1);
        EXPECT_TRUE(ok2);
        EXPECT_EQ(rig.mock.xstsCalls - before, 2);
        EXPECT_LT(elapsed, std::chrono::milliseconds(750));
        EXPECT_EQ(one->LockTimeouts(), 0);
        EXPECT_EQ(two->LockTimeouts(), 0);
        const auto disk = rig.Disk();
        ASSERT_TRUE(disk);
        EXPECT_TRUE(disk->root()["xsts"].contains(kMultiplayerParty));
        EXPECT_TRUE(disk->root()["xsts"].contains(kPlayFabParty));
        EXPECT_TRUE(disk->root()["xsts"].contains(kLiveParty));
    }

    TEST(AccountLifecycle, XstsCoordinationFailuresDoNotBypass) {
#ifndef _WIN32
        Rig rig("xstsblocked");
        std::string err, header, xuid;
        {
            auto warm = rig.Launch();
            xbox::Account account(warm);
            EXPECT_TRUE(account.AuthorizationHeader(kLiveParty, header, xuid, err));
        }
        const int before = rig.mock.xstsCalls;
        const std::string keyLock =
            rig.path + ".lock.x" +
            auth::policy::Fingerprint(std::string("xsts:") + kMultiplayerParty).substr(0, 16);
        const int fd = open(keyLock.c_str(), O_RDWR | O_CREAT, 0600);
        EXPECT_GE(fd, 0);
        EXPECT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);
        auto store = rig.Launch({}, 300);
        xbox::Account account(store);
        EXPECT_FALSE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, err));
        EXPECT_FALSE(err.empty());
        EXPECT_EQ(rig.mock.xstsCalls, before);
        EXPECT_GE(store->LockTimeouts(), 1);
        EXPECT_TRUE(account.AuthorizationHeader(kPlayFabParty, header, xuid, err));
        EXPECT_EQ(rig.mock.xstsCalls, before + 1);
        flock(fd, LOCK_UN);
        EXPECT_TRUE(account.AuthorizationHeader(kMultiplayerParty, header, xuid, err));
        EXPECT_EQ(rig.mock.xstsCalls, before + 2);

        Rig cancelled("xstscancel");
        {
            auto warm = cancelled.Launch();
            xbox::Account a(warm);
            EXPECT_TRUE(a.AuthorizationHeader(kLiveParty, header, xuid, err));
        }
        const int base = cancelled.mock.xstsCalls;
        const std::string lockPath =
            cancelled.path + ".lock.x" +
            auth::policy::Fingerprint(std::string("xsts:") + kMultiplayerParty).substr(0, 16);
        const int fd2 = open(lockPath.c_str(), O_RDWR | O_CREAT, 0600);
        EXPECT_GE(fd2, 0);
        EXPECT_EQ(flock(fd2, LOCK_EX | LOCK_NB), 0);
        auto waiting = cancelled.Launch({}, 60000);
        xbox::Account waiter(waiting);
        bool ok = true;
        std::string werr, wh, wx;
        const auto begin = std::chrono::steady_clock::now();
        std::thread t([&] {
            ok = waiter.AuthorizationHeader(kMultiplayerParty, wh, wx, werr);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        waiter.Cancel();
        t.join();
        EXPECT_FALSE(ok);
        EXPECT_LT(std::chrono::steady_clock::now() - begin, std::chrono::seconds(5));
        EXPECT_EQ(cancelled.mock.xstsCalls, base);
        flock(fd2, LOCK_UN);
        close(fd2);
        close(fd);
#endif
    }

    TEST(AccountLifecycle, IndependentAccountsAcrossInstances) {
        Rig rig("accounts2", "");
        rig.mock.sisuDelayMs = 400;
        const std::string a = (rig.dir / "a.json").string();
        const std::string b = (rig.dir / "b.json").string();
        {
            std::ofstream(a) << R"({"refreshToken":"refresh-A"})";
            std::ofstream(b) << R"({"refreshToken":"refresh-B"})";
        }
        auto a1 = rig.Launch(a), a2 = rig.Launch(a), b1 = rig.Launch(b), b2 = rig.Launch(b);
        std::vector<std::string> headers(4), errors(4);
        std::vector<int> ok(4, 0);
        std::vector<std::thread> threads;
        const std::vector<std::shared_ptr<auth::TokenStore>> stores{a1, a2, b1, b2};
        const auto begin = std::chrono::steady_clock::now();
        for (int i = 0; i < 4; i++)
            threads.emplace_back([&, i] {
                xbox::Account account(stores[i]);
                std::string x;
                ok[i] = account.AuthorizationHeader(kMultiplayerParty, headers[i], x, errors[i]);
            });
        for (auto& t : threads)
            t.join();
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin);
        EXPECT_TRUE(ok[0]);
        EXPECT_TRUE(ok[1]);
        EXPECT_TRUE(ok[2]);
        EXPECT_TRUE(ok[3]);
        EXPECT_THAT(headers[0], testing::HasSubstr("x=uhsA;"));
        EXPECT_THAT(headers[1], testing::HasSubstr("x=uhsA;"));
        EXPECT_THAT(headers[2], testing::HasSubstr("x=uhsB;"));
        EXPECT_THAT(headers[3], testing::HasSubstr("x=uhsB;"));
        EXPECT_EQ(rig.mock.sisuCalls, 2);
        EXPECT_EQ(rig.mock.deviceAuths, 2);
        EXPECT_EQ(rig.mock.refreshes, 2);
        EXPECT_LT(elapsed, std::chrono::milliseconds(2800));
        const auto diskA = rig.Disk(a);
        const auto diskB = rig.Disk(b);
        ASSERT_TRUE(diskA);
        ASSERT_TRUE(diskB);
        EXPECT_TRUE(diskA->root()["refreshToken"].str() == "refresh-1" ||
                    diskA->root()["refreshToken"].str() == "refresh-A");
        EXPECT_NE(diskA->root()["deviceId"].str(), diskB->root()["deviceId"].str());

        xbox::Account::SignOut(a);
        EXPECT_FALSE(std::filesystem::exists(a));
        EXPECT_TRUE(std::filesystem::exists(b));
        auto b3 = rig.Launch(b);
        xbox::Account again(b3);
        std::string h, x, e;
        const int sisuBefore = rig.mock.sisuCalls;
        EXPECT_TRUE(again.AuthorizationHeader(kMultiplayerParty, h, x, e));
        EXPECT_EQ(rig.mock.sisuCalls, sisuBefore);
        EXPECT_THAT(h, testing::HasSubstr("x=uhsB;"));
    }

    TEST(AccountLifecycle, LateRefreshAfterSignOutIsDropped) {
        Rig rig("late", "");
        rig.mock.sisuDelayMs = 400;
        const std::string a = (rig.dir / "a.json").string();
        const std::string b = (rig.dir / "b.json").string();
        {
            std::ofstream(a) << R"({"refreshToken":"refresh-A"})";
            std::ofstream(b) << R"({"refreshToken":"refresh-B"})";
        }
        auto storeA = rig.Launch(a);
        auto storeB = rig.Launch(b);
        bool okA = true, okB = false;
        std::string errA, errB, h, x;
        std::thread ta([&] {
            xbox::Account account(storeA);
            okA = account.AuthorizationHeader(kMultiplayerParty, h, x, errA);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        std::thread out([&] {
            storeA->Clear();
        });
        std::thread tb([&] {
            xbox::Account account(storeB);
            std::string hb, xb;
            okB = account.AuthorizationHeader(kMultiplayerParty, hb, xb, errB);
        });
        ta.join();
        out.join();
        tb.join();
        EXPECT_FALSE(okA);
        EXPECT_FALSE(std::filesystem::exists(a));
        EXPECT_TRUE(storeA->Current()->data.sisu.user.token.empty());
        EXPECT_TRUE(okB);
        EXPECT_TRUE(rig.Disk(b));
        EXPECT_EQ(rig.Disk(b)->root()["sisu"]["user"]["token"].str().find("user-token-B"), 0);
    }

}
