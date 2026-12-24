#include "client/services/account/AccountService.hpp"
#include "util/FileIo.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <thread>

using namespace perlin::services;
namespace fs = std::filesystem;
using Clock = AccountService::Clock;

namespace {

    struct Script {
        bool signInOk = true;
        std::string signInError = "denied";
        std::string gamertag = "Tag";
        bool fetchOk = true;
        bool hasSaved = true;
        bool savedOk = true;
        std::string url = "https://login", code = "ABCD";
        std::atomic<int> cancels{0};
        std::atomic<int> opened{0};
        std::atomic<int> cancelledSignIns{0};
        std::map<std::string, std::string> tagByPath;
        std::function<void()> duringSignIn;
        std::function<void()> duringFetch;
        std::atomic<bool> blockUntilCancel{false};
    };

    class FakeLogin : public AccountService::Login {
    public:
        FakeLogin(Script& s, std::string p) : script(s), path(std::move(p)) {
            script.opened++;
        }
        bool HasSavedLogin() const override {
            return script.hasSaved;
        }
        void Cancel() override {
            script.cancels++;
            cancelled = true;
        }
        bool SignIn(const AccountService::Prompt& prompt, std::string& error) override {
            prompt(script.url, script.code);
            if (script.duringSignIn)
                script.duringSignIn();
            while (script.blockUntilCancel && !cancelled)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (cancelled) {
                script.cancelledSignIns++;
                error = "cancelled";
                return false;
            }
            if (!script.signInOk) {
                error = script.signInError;
                return false;
            }
            std::ofstream(path) << "{}";
            return true;
        }
        bool SignInSaved(std::string& error) override {
            if (!script.savedOk)
                error = "expired";
            return script.savedOk;
        }
        std::shared_ptr<perlin::xbox::Account> Native() const override {
            return nullptr;
        }
        bool FetchGamertag(std::string& tag, std::string& error) override {
            if (script.duringFetch)
                script.duringFetch();
            if (!script.fetchOk) {
                error = "no tag";
                return false;
            }
            auto it = script.tagByPath.find(path);
            tag = it != script.tagByPath.end() ? it->second : script.gamertag;
            return true;
        }

    private:
        Script& script;
        std::string path;
        std::atomic<bool> cancelled{false};
    };

    struct Rig {
        fs::path dir;
        Script script;
        std::deque<std::function<void()>> queue;
        std::vector<std::string> logs;
        std::vector<std::pair<std::string, std::string>> shown;
        std::unique_ptr<AccountService> service;

        explicit Rig(bool online = false, const std::string& player = {}, const std::string& tag = "t") {
            static std::atomic<int> n{0};
            dir = fs::temp_directory_path() /
                  ("perlin_acct_" + tag + std::to_string(n++) + "_" + std::to_string(std::random_device{}()));
            fs::remove_all(dir);
            fs::create_directories(dir);
            Make(online, player);
        }
        ~Rig() {
            service.reset();
            std::error_code ec;
            fs::remove_all(dir, ec);
        }
        void Make(bool online, const std::string& player, bool inlineExec = false) {
            service.reset();
            AccountService::Config c;
            c.dataDir = dir.string();
            c.onlineLogin = online;
            c.playerName = player;
            c.openLogin = [this](const std::string& p) -> std::shared_ptr<AccountService::Login> {
                return std::make_shared<FakeLogin>(script, p);
            };
            c.submit = [this, inlineExec](std::function<void()> job) {
                if (inlineExec)
                    job();
                else
                    queue.push_back(std::move(job));
                return true;
            };
            AccountService::Hooks h;
            h.showSignInCode = [this](const std::string& u, const std::string& co) {
                shown.emplace_back(u, co);
            };
            h.log = [this](const std::string& m) {
                logs.push_back(m);
            };
            service = std::make_unique<AccountService>(std::move(c), std::move(h));
        }
        void Drain() {
            while (!queue.empty()) {
                auto job = std::move(queue.front());
                queue.pop_front();
                job();
            }
        }
        bool Exists(const std::string& rel) const {
            return fs::exists(dir / rel);
        }
    };

    std::string Slurp(const fs::path& p) {
        const std::string contents = perlin::file::Read(p);
        return contents;
    }

    TEST(AccountService, SignInSuccess) {
        Rig r;
        EXPECT_TRUE(r.service->Entries().empty());
        r.service->BeginSignIn(AccountEdition::Bedrock);
        EXPECT_EQ(r.service->SignInProgress().state, AccountService::SignInState::Waiting);
        EXPECT_EQ(r.queue.size(), 1);
        r.script.gamertag = "Steve";
        r.script.duringFetch = [&] {
            const auto progress = r.service->SignInProgress();
            EXPECT_EQ(progress.state, AccountService::SignInState::Waiting);
            EXPECT_EQ(progress.status, "Finishing account setup...");
        };
        r.Drain();
        const auto view = r.service->SignInProgress();
        EXPECT_EQ(view.state, AccountService::SignInState::Done);
        EXPECT_EQ(view.url, "https://login");
        EXPECT_EQ(view.code, "ABCD");
        ASSERT_EQ(r.shown.size(), 1);
        EXPECT_EQ(r.shown[0].second, "ABCD");
        EXPECT_TRUE(r.service->Poll());
        EXPECT_FALSE(r.service->Poll());
        EXPECT_EQ(r.service->Entries().size(), 1);
        const AccountEntry* a = r.service->Active();
        ASSERT_TRUE(a);
        EXPECT_TRUE(a->microsoft);
        EXPECT_EQ(a->name, "Steve");
        ASSERT_TRUE(a);
        EXPECT_TRUE(r.Exists(a->authFile));
        EXPECT_TRUE(r.service->Active()->signsInTo(AccountEdition::Bedrock));
        EXPECT_EQ(r.service->ActiveAuthPath(), r.service->AuthPath(*a));
        EXPECT_EQ(r.service->SignInProgress().state, AccountService::SignInState::Idle);
        EXPECT_THAT(Slurp(r.dir / "accounts.json"), testing::HasSubstr("Steve"));
    }

    TEST(AccountService, SignInFailure) {
        Rig r;
        r.script.signInOk = false;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        const auto view = r.service->SignInProgress();
        EXPECT_EQ(view.state, AccountService::SignInState::Failed);
        EXPECT_EQ(view.status, "Sign-in failed: denied");
        EXPECT_FALSE(r.service->Poll());
        EXPECT_TRUE(r.service->Entries().empty());
        r.service->CancelSignIn();
        EXPECT_EQ(r.service->SignInProgress().state, AccountService::SignInState::Idle);
        EXPECT_EQ(r.script.cancels, 1);
    }

    TEST(AccountService, SignInUnnamed) {
        Rig r;
        r.script.fetchOk = false;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        EXPECT_TRUE(r.service->Poll());
        EXPECT_TRUE(r.service->Active());
        EXPECT_TRUE(r.service->Active()->name.empty());
    }

    TEST(AccountService, CancelRemovesAuthFile) {
        Rig r;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        std::string authRel;
        r.script.duringSignIn = [&] {};
        r.Drain();
        EXPECT_TRUE(fs::exists(r.dir / "accounts"));
        std::size_t files = 0;
        for (auto& e : fs::directory_iterator(r.dir / "accounts"))
            files += e.is_regular_file();
        EXPECT_EQ(files, 1);
        r.service->CancelSignIn();
        files = 0;
        for (auto& e : fs::directory_iterator(r.dir / "accounts"))
            files += e.is_regular_file();
        EXPECT_EQ(files, 0);
        EXPECT_FALSE(r.service->Poll());
        EXPECT_TRUE(r.service->Entries().empty());
    }

    TEST(AccountService, SupersededFlowIgnored) {
        Rig r;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.service->BeginSignIn(AccountEdition::Bedrock);
        ASSERT_EQ(r.queue.size(), 2);
        EXPECT_EQ(r.script.cancels, 1);
        r.script.gamertag = "First";
        auto stale = std::move(r.queue.front());
        r.queue.pop_front();
        stale();
        EXPECT_EQ(r.service->SignInProgress().state, AccountService::SignInState::Waiting);
        EXPECT_FALSE(r.service->Poll());
        r.script.gamertag = "Second";
        r.Drain();
        EXPECT_TRUE(r.service->Poll());
        EXPECT_EQ(r.service->Entries().size(), 1);
        EXPECT_EQ(r.service->Active()->name, "Second");
        std::size_t files = 0;
        for (auto& e : fs::directory_iterator(r.dir / "accounts"))
            files += e.is_regular_file();
        EXPECT_EQ(files, 1);
    }

    TEST(AccountService, CancelAfterDoneDropsResult) {
        Rig r;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        r.service->CancelSignIn();
        EXPECT_FALSE(r.service->Poll());
        EXPECT_TRUE(r.service->Entries().empty());
    }

    TEST(AccountService, Unavailable) {
        Rig r;
        Rig r2;
        r2.Make(false, {});
        AccountService::Config c;
        c.dataDir = r.dir.string();
        c.openLogin = [&](const std::string& p) -> std::shared_ptr<AccountService::Login> {
            return std::make_shared<FakeLogin>(r.script, p);
        };
        c.submit = [&](std::function<void()> j) {
            r.queue.push_back(std::move(j));
            return true;
        };
        c.signInUnavailable = [] {
            return std::string("no relay");
        };
        AccountService svc(std::move(c), {});
        svc.BeginSignIn(AccountEdition::Bedrock);
        const auto view = svc.SignInProgress();
        EXPECT_EQ(view.state, AccountService::SignInState::Failed);
        EXPECT_EQ(view.status, "no relay");
        EXPECT_TRUE(r.queue.empty());
        svc.Stop();
    }

    TEST(AccountService, BackfillAndThrottle) {
        Rig r;
        r.service->AddMicrosoft("", "accounts/a.json");
        r.service->AddMicrosoft("Named", "accounts/b.json");
        r.service->AddMicrosoft("", "accounts/c.json");
        r.script.tagByPath[(r.dir / "accounts/a.json").string()] = "Alpha";
        r.script.tagByPath[(r.dir / "accounts/c.json").string()] = "Gamma";
        const auto t0 = Clock::now();
        r.service->BackfillGamertags(t0);
        EXPECT_EQ(r.queue.size(), 2);
        r.service->BackfillGamertags(t0 + std::chrono::seconds(5));
        EXPECT_EQ(r.queue.size(), 2);
        r.Drain();
        EXPECT_FALSE(r.service->Poll());
        std::map<std::string, std::string> byAuth;
        for (auto& e : r.service->Entries())
            byAuth[e.authFile] = e.name;
        EXPECT_EQ(byAuth["accounts/a.json"], "Alpha");
        EXPECT_EQ(byAuth["accounts/b.json"], "Named");
        EXPECT_EQ(byAuth["accounts/c.json"], "Gamma");
        r.service->BackfillGamertags(t0 + std::chrono::seconds(31));
        EXPECT_TRUE(r.queue.empty());
    }

    TEST(AccountService, BackfillFailureLogged) {
        Rig r;
        r.service->AddMicrosoft("", "accounts/a.json");
        r.script.savedOk = false;
        r.service->BackfillGamertags(Clock::now());
        r.Drain();
        EXPECT_FALSE(r.service->Poll());
        EXPECT_TRUE(r.service->Entries().front().name.empty());
        ASSERT_EQ(r.logs.size(), 1);
        EXPECT_THAT(r.logs[0], testing::HasSubstr("expired"));
        Rig q;
        q.service->AddMicrosoft("", "accounts/a.json");
        q.script.hasSaved = false;
        q.service->BackfillGamertags(Clock::now());
        q.Drain();
        EXPECT_TRUE(q.logs.empty());
        EXPECT_FALSE(q.service->Poll());
    }

    TEST(AccountService, NoteGamertagApplied) {
        Rig r;
        r.service->AddMicrosoft("", "accounts/a.json");
        r.service->NoteGamertag(r.service->ActiveId(), "Later");
        EXPECT_TRUE(r.service->Entries().front().name.empty());
        r.service->Poll();
        EXPECT_EQ(r.service->Entries().front().name, "Later");
    }

    TEST(AccountService, ActiveAndPersistence) {
        std::string firstId;
        fs::path dir;
        {
            Rig r(false, "Alex");
            dir = r.dir;
            ASSERT_EQ(r.service->Entries().size(), 1);
            EXPECT_EQ(r.service->Active()->name, "Alex");
            EXPECT_FALSE(r.service->HasBedrockAccount());
            EXPECT_EQ(r.service->ActiveAuthPath(), r.dir.string() + "/auth.json");
            r.service->AddOffline("Bob");
            EXPECT_EQ(r.service->Active()->name, "Bob");
            r.service->AddOffline("Alex");
            ASSERT_EQ(r.service->Entries().size(), 2);
            EXPECT_EQ(r.service->Active()->name, "Alex");
            r.service->SetSkin(r.service->ActiveId(), "s.png", "c.png");
            firstId = r.service->ActiveId();
            EXPECT_EQ(r.service->SetActive("nope"), false);
            r.Make(false, "ignored");
            ASSERT_EQ(r.service->Entries().size(), 2);
            EXPECT_EQ(r.service->ActiveId(), firstId);
            EXPECT_TRUE(r.service->Active()->skinKnown);
            EXPECT_EQ(r.service->Active()->skin, "s.png");
            EXPECT_EQ(r.service->Active()->cape, "c.png");
            const std::string other = r.service->Entries()[0].id == firstId ? r.service->Entries()[1].id
                                                                            : r.service->Entries()[0].id;
            EXPECT_TRUE(r.service->SetActive(other));
            r.service->Remove(other);
            EXPECT_EQ(r.service->Entries().size(), 1);
            EXPECT_EQ(r.service->ActiveId(), firstId);
            r.service->Remove(firstId);
            EXPECT_TRUE(r.service->Entries().empty());
            EXPECT_EQ(r.service->Active(), nullptr);
            EXPECT_FALSE(r.service->HasBedrockAccount());
        }
    }

    TEST(AccountService, JavaAccountPersistence) {
        Rig r;
        r.script.gamertag = "SameName";
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        EXPECT_TRUE(r.service->Poll());
        const auto bedrockId = r.service->ActiveId();
        r.service->BeginSignIn(AccountEdition::Java);
        r.Drain();
        EXPECT_TRUE(r.service->Poll());
        EXPECT_EQ(r.service->Entries().size(), 2);
        EXPECT_TRUE(r.service->Active());
        EXPECT_TRUE(r.service->Active()->signsInTo(AccountEdition::Java));
        EXPECT_FALSE(r.service->Active()->signsInTo(AccountEdition::Bedrock));
        const auto javaId = r.service->ActiveId();
        EXPECT_NE(javaId, bedrockId);
        r.Make(false, {});
        EXPECT_EQ(r.service->Entries().size(), 2);
        EXPECT_EQ(r.service->ActiveId(), javaId);
        EXPECT_TRUE(r.service->Active());
        EXPECT_TRUE(r.service->Active()->signsInTo(AccountEdition::Java));
        EXPECT_TRUE(fs::exists(r.service->ActiveAuthPath()));
        r.service->SetSkin(bedrockId, "test.png", "");
        r.Make(false, {});
        EXPECT_EQ(r.service->Entries().size(), 2);
        EXPECT_EQ(r.service->ActiveId(), javaId);
        EXPECT_TRUE(r.service->SetActive(bedrockId));
        EXPECT_TRUE(r.service->Active()->signsInTo(AccountEdition::Bedrock));
        EXPECT_TRUE(r.service->Active());
        EXPECT_FALSE(r.service->Active()->signsInTo(AccountEdition::Java));
    }

    TEST(AccountService, LegacyMigration) {
        Rig r(false, {}, "legacy");
        r.service.reset();
        fs::remove(r.dir / "accounts.json");
        std::ofstream(r.dir / "auth.json") << "{}";
        r.Make(true, "Offy");
        EXPECT_EQ(r.service->Entries().size(), 2);
        EXPECT_TRUE(r.service->Active()->microsoft);
        EXPECT_EQ(r.service->Active()->authFile, "auth.json");
        EXPECT_EQ(r.service->ActiveAuthPath(), r.dir.string() + "/auth.json");
        r.Make(false, "Offy");
        EXPECT_EQ(r.service->Entries().size(), 2);
        EXPECT_TRUE(r.service->Active()->microsoft);
    }

    TEST(AccountService, StopWaitsForRunningWork) {
        Rig r;
        r.script.blockUntilCancel = true;
        std::vector<std::thread> threads;
        std::atomic<int> finished{0};
        AccountService::Config c;
        c.dataDir = r.dir.string();
        c.openLogin = [&](const std::string& p) -> std::shared_ptr<AccountService::Login> {
            return std::make_shared<FakeLogin>(r.script, p);
        };
        c.submit = [&](std::function<void()> job) {
            threads.emplace_back([&finished, job = std::move(job)] {
                job();
                finished++;
            });
            return true;
        };
        std::atomic<bool> prompted{false};
        AccountService::Hooks h;
        h.showSignInCode = [&](const std::string&, const std::string&) {
            prompted = true;
        };
        {
            AccountService svc(std::move(c), std::move(h));
            svc.BeginSignIn(AccountEdition::Bedrock);
            while (!prompted)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            svc.Stop();
            EXPECT_GE(r.script.cancels, 1);
            // Stop owns the submitted job, not the caller's thread epilogue.
            EXPECT_EQ(r.script.cancelledSignIns.load(), 1);
            svc.BeginSignIn(AccountEdition::Bedrock);
            EXPECT_EQ(threads.size(), 1);
            EXPECT_FALSE(svc.Poll());
        }
        for (auto& t : threads)
            t.join();
        EXPECT_EQ(finished.load(), 1);
    }

    TEST(AccountService, RejectedSubmitDoesNotWedgeStop) {
        Rig r;
        AccountService::Config c;
        c.dataDir = r.dir.string();
        c.openLogin = [&](const std::string& p) -> std::shared_ptr<AccountService::Login> {
            return std::make_shared<FakeLogin>(r.script, p);
        };
        c.submit = [](std::function<void()>) {
            return false;
        };
        AccountService svc(std::move(c), {});
        svc.BeginSignIn(AccountEdition::Bedrock);
        EXPECT_EQ(svc.SignInProgress().state, AccountService::SignInState::Failed);
        EXPECT_EQ(svc.SignInProgress().status, "Unable to start sign-in task. Please retry.");
        const auto start = Clock::now();
        svc.Stop();
        EXPECT_LT(Clock::now() - start, std::chrono::seconds(2));
    }

    TEST(AccountService, ConcurrentPollAndNotes) {
        Rig r;
        r.service->AddMicrosoft("", "accounts/a.json");
        const std::string id = r.service->ActiveId();
        std::atomic<bool> stop{false};
        std::thread writer([&] {
            for (int i = 0; i < 2000; i++)
                r.service->NoteGamertag(id, "n" + std::to_string(i));
            stop = true;
        });
        while (!stop)
            r.service->Poll();
        writer.join();
        r.service->Poll();
        EXPECT_EQ(r.service->Entries().front().name, "n1999");
    }

    TEST(AccountService, ConnectSignInNamesUnnamedAccount) {
        Rig r;
        r.script.fetchOk = false;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        EXPECT_TRUE(r.service->Poll());
        EXPECT_TRUE(r.service->Active()->name.empty());
        r.script.fetchOk = true;
        r.script.gamertag = "Alex";
        const int opened = r.script.opened;
        auto connect = r.service->OpenConnectLogin();
        EXPECT_EQ(r.script.opened, opened + 1);
        EXPECT_TRUE(connect.login);
        EXPECT_EQ(connect.authPath, r.service->ActiveAuthPath());
        EXPECT_EQ(connect.nameAccountId, r.service->ActiveId());
        std::vector<std::string> prompts;
        const auto outcome =
            r.service->SignInForConnect(connect, [&](const std::string&, const std::string& code) {
                prompts.push_back(code);
            });
        EXPECT_TRUE(outcome.signedIn);
        EXPECT_TRUE(outcome.error.empty());
        ASSERT_EQ(prompts.size(), 1);
        EXPECT_EQ(prompts[0], "ABCD");
        r.service->Poll();
        EXPECT_EQ(r.service->Active()->name, "Alex");
    }

    TEST(AccountService, ConnectSignInKeepsNamedAccount) {
        Rig r;
        r.script.gamertag = "Steve";
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        EXPECT_TRUE(r.service->Poll());
        r.script.gamertag = "Other";
        auto connect = r.service->OpenConnectLogin();
        EXPECT_TRUE(connect.nameAccountId.empty());
        EXPECT_TRUE(
            r.service->SignInForConnect(connect, [](const std::string&, const std::string&) {}).signedIn);
        EXPECT_FALSE(r.service->Poll());
        EXPECT_EQ(r.service->Active()->name, "Steve");
    }

    TEST(AccountService, ConnectSignInFailureReportsError) {
        Rig r;
        r.script.fetchOk = false;
        r.service->BeginSignIn(AccountEdition::Bedrock);
        r.Drain();
        r.service->Poll();
        r.script.signInOk = false;
        r.script.fetchOk = true;
        auto connect = r.service->OpenConnectLogin();
        const auto outcome =
            r.service->SignInForConnect(connect, [](const std::string&, const std::string&) {});
        EXPECT_FALSE(outcome.signedIn);
        EXPECT_EQ(outcome.error, "denied");
        EXPECT_FALSE(r.service->Poll());
        EXPECT_TRUE(r.service->Active()->name.empty());
        AccountService::ConnectLogin none;
        EXPECT_FALSE(
            r.service->SignInForConnect(none, [](const std::string&, const std::string&) {}).signedIn);
    }

    TEST(AccountService, LinkedAccounts) {
        Rig r;
        auto& service = *r.service;
        service.AddMicrosoft("Another", "accounts/auth-other.json");
        const auto other = service.ActiveId();
        service.AddMicrosoft("notchyves", "accounts/auth-bedrock.json");
        const auto bedrock = service.ActiveId();
        EXPECT_EQ(service.ForEdition(AccountEdition::Bedrock)->id, bedrock);
        EXPECT_EQ(service.ForEdition(AccountEdition::Java), nullptr);
        EXPECT_THAT(service.EditionError(AccountEdition::Java), testing::HasSubstr("Java account"));
        service.AddMicrosoft("notchyves", "accounts/java-auth-java.json");
        const auto java = service.ActiveId();
        EXPECT_NE(java, bedrock);
        EXPECT_EQ(service.ForEdition(AccountEdition::Bedrock), nullptr);
        EXPECT_THAT(service.EditionError(AccountEdition::Bedrock), testing::HasSubstr("Bedrock account"));
        EXPECT_FALSE(service.HasBedrockAccount());
        EXPECT_FALSE(service.Link(java));
        service.SetSkin(java, "linked-skin.png", "linked-cape.png");
        EXPECT_TRUE(service.Link(bedrock));
        EXPECT_EQ(service.ForEdition(AccountEdition::Bedrock)->skin, "linked-skin.png");
        EXPECT_EQ(service.ForEdition(AccountEdition::Bedrock)->cape, "linked-cape.png");
        service.SetSkin(bedrock, "new-skin.png", "");
        EXPECT_EQ(service.ForEdition(AccountEdition::Java)->skin, "new-skin.png");
        EXPECT_TRUE(service.ForEdition(AccountEdition::Java)->cape.empty());
        EXPECT_EQ(service.ActiveId(), java);
        EXPECT_EQ(service.ForEdition(AccountEdition::Bedrock)->id, bedrock);
        EXPECT_EQ(service.ForEdition(AccountEdition::Java)->id, java);
        EXPECT_TRUE(service.EditionError(AccountEdition::Bedrock).empty());
        EXPECT_TRUE(service.EditionError(AccountEdition::Java).empty());
        EXPECT_TRUE(service.HasBedrockAccount());
        EXPECT_TRUE(service.BedrockAuthPath().ends_with("accounts/auth-bedrock.json"));
        auto bedrockLogin = service.OpenConnectLogin(service.ForEdition(AccountEdition::Bedrock));
        auto javaLogin = service.OpenConnectLogin(service.ForEdition(AccountEdition::Java));
        EXPECT_TRUE(bedrockLogin.authPath.ends_with("accounts/auth-bedrock.json"));
        EXPECT_TRUE(javaLogin.authPath.ends_with("accounts/java-auth-java.json"));
        EXPECT_NE(bedrockLogin.authPath, javaLogin.authPath);
        EXPECT_FALSE(service.Link(other));
        EXPECT_TRUE(service.SetActive(bedrock));
        EXPECT_EQ(service.ForEdition(AccountEdition::Java)->id, java);
        EXPECT_TRUE(service.SetActive(java));
        r.Make(false, "");
        EXPECT_EQ(r.service->ActiveId(), java);
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Bedrock)->id, bedrock);
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Bedrock)->skin, "new-skin.png");
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Java)->skin, "new-skin.png");
        EXPECT_TRUE(r.service->Unlink(bedrock));
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Bedrock), nullptr);
        EXPECT_TRUE(r.service->Link(bedrock));
        r.service->Remove(bedrock);
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Bedrock), nullptr);
        EXPECT_TRUE(r.service->Active()->linkedId.empty());
        EXPECT_TRUE(r.service->Link(other)); // explicit linking is allowed for different names
        r.service->AddOffline("LocalPlayer");
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Bedrock)->name, "LocalPlayer");
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Java)->name, "LocalPlayer");
        EXPECT_FALSE(r.service->Link(java));
        EXPECT_TRUE(r.service->SetActive(other));
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Java)->id, java);
        // Reauthentication with a new auth file must not assume the username proves identity.
        r.service->AddMicrosoft("notchyves", "accounts/java-auth-new.json");
        EXPECT_EQ(r.service->ActiveId(), java);
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Bedrock), nullptr);
        EXPECT_TRUE(r.service->SetActive(other));
        EXPECT_EQ(r.service->ForEdition(AccountEdition::Java), nullptr);
    }

    TEST(AccountService, ConnectCancelAndStopCancelLogin) {
        Rig r;
        r.script.blockUntilCancel = true;
        auto connect = r.service->OpenConnectLogin();
        AccountService::ConnectOutcome outcome;
        std::thread worker([&] {
            outcome = r.service->SignInForConnect(connect, [](const std::string&, const std::string&) {});
        });
        while (r.script.cancels == 0) {
            r.service->CancelConnect();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        worker.join();
        EXPECT_FALSE(outcome.signedIn);
        EXPECT_EQ(outcome.error, "cancelled");

        Rig stopRig;
        stopRig.script.blockUntilCancel = true;
        auto second = stopRig.service->OpenConnectLogin();
        std::thread blocked([&] {
            stopRig.service->SignInForConnect(second, [](const std::string&, const std::string&) {});
        });
        stopRig.service->Stop();
        blocked.join();
        EXPECT_GE(stopRig.script.cancels, 1);
    }
}
