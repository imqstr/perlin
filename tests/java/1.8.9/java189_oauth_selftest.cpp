#include "network/java/JavaOAuth.hpp"
#include "network/http/Http.hpp"
#include "network/xbox/TokenStore.hpp"
#include "client/services/account/JavaLogin.hpp"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <chrono>
#include <deque>

using namespace perlin;

// Isolate the actual JavaLogin implementation from the network and disk. All
// credentials below are synthetic; this executable never makes a real request.
namespace perlin::auth {
    class TokenStore::FileLock {};
    TokenStore::TokenStore(std::string p, Options o)
        : path(std::move(p)), clock(std::move(o.clock)), lockTimeoutMs(o.lockTimeoutMs),
          current(std::make_shared<State>()) {}
    TokenStore::~TokenStore() = default;
    std::shared_ptr<TokenStore> TokenStore::Open(const std::string& p) {
        static std::map<std::string, std::shared_ptr<TokenStore>> stores;
        auto& store = stores[p];
        if (!store) {
            struct Real : Clock {
                int64_t NowNanos() const override {
                    return std::chrono::system_clock::now().time_since_epoch() / std::chrono::nanoseconds(1);
                }
            };
            store = std::make_shared<TokenStore>(p, Options{.clock = std::make_shared<Real>()});
        }
        return store;
    }
    Snapshot TokenStore::Refresh() {
        return current;
    }
    void TokenStore::Publish(const Mutator& m) {
        auto next = std::make_shared<State>(*current);
        m(*next);
        current = next;
    }
}
namespace {
    struct RequestFixture {
        std::string host, path, method, contains, response;
        int status = 200;
    };
    std::deque<RequestFixture> requests;
}
namespace perlin::http {
    Response Request(const std::string& host, uint16_t port, bool tls, const std::string& method,
                     const std::string& path, const std::string& body, const std::string& type,
                     const std::map<std::string, std::string>& headers, int) {
        EXPECT_FALSE(requests.empty()) << "unexpected HTTP request";
        auto expected = requests.front();
        requests.pop_front();
        EXPECT_TRUE(tls) << "expected HTTPS endpoint";
        EXPECT_EQ(port, 443);
        EXPECT_EQ(host, expected.host);
        EXPECT_EQ(path, expected.path);
        EXPECT_EQ(method, expected.method);
        EXPECT_THAT(body, testing::HasSubstr(expected.contains)) << "expected request payload";
        if (method == "GET") {
            EXPECT_TRUE(headers.contains("Authorization")) << "profile requests use game access token";
            EXPECT_EQ(headers.at("Authorization"), "Bearer fixture-game-token");
        }
        if (host == "login.live.com" || host == "login.microsoftonline.com")
            EXPECT_EQ(type, "application/x-www-form-urlencoded") << "OAuth form encoding";
        return {expected.status, expected.response, {}, {}};
    }
}
namespace {
    constexpr const char* profileResponse =
        R"({"id":"0123456789abcdef0123456789abcdef","name":"FixtureUser"})";
    void ProfileRequest(int status = 200) {
        requests.push_back({"api.minecraftservices.com", "/minecraft/profile", "GET", "",
                            status == 200 ? profileResponse : "{}", status});
    }
    void Exchange(bool owned = true, bool lasting = false) {
        requests.push_back({"user.auth.xboxlive.com", "/user/authenticate", "POST", "t=fixture-msa",
                            R"({"Token":"fixture-xbl"})"});
        requests.push_back({"xsts.auth.xboxlive.com", "/xsts/authorize", "POST", "fixture-xbl",
                            R"({"Token":"fixture-xsts","DisplayClaims":{"xui":[{"uhs":"123"}]}})"});
        requests.push_back({"api.minecraftservices.com", "/authentication/login_with_xbox", "POST",
                            "XBL3.0 x=123;fixture-xsts",
                            lasting ? R"({"access_token":"fixture-game-token","expires_in":86400})"
                                    : R"({"access_token":"fixture-game-token"})"});
        requests.push_back({"api.minecraftservices.com", "/entitlements/mcstore", "GET", "",
                            owned ? R"({"items":[{"name":"game_minecraft"}]})" : R"({"items":[]})"});
        if (owned)
            ProfileRequest();
    }
    static constexpr const char* tokenResponse =
        R"({"access_token":"fixture-msa","refresh_token":"fixture-refresh"})";
}
TEST(Java189Oauth, SignsInAndMigrates) {
    using namespace perlin::java;
    EXPECT_EQ(kJavaAppId, "00000000402b5328") << "fixed Live client ID";
    auto d = OAuthClient::DeviceCode(), p = OAuthClient::Poll("a+b&c"), r = OAuthClient::Refresh("a+b&c");
    EXPECT_EQ(d.host, "login.live.com") << "Live device code request";
    EXPECT_EQ(d.path, "/oauth20_connect.srf");
    EXPECT_EQ(
        d.body,
        "client_id=00000000402b5328&scope=service%3A%3Auser.auth.xboxlive.com%3A%3AMBI_SSL&response_type=device_code");
    EXPECT_EQ(p.path, "/oauth20_token.srf") << "Live poll form";
    EXPECT_THAT(p.body, testing::HasSubstr("device_code=a%2Bb%26c"));
    EXPECT_EQ(r.path, p.path) << "Live refresh form";
    EXPECT_THAT(r.body, testing::HasSubstr("refresh_token=a%2Bb%26c"));
    EXPECT_EQ(DeviceVerificationUrl("http://www.microsoft.com/link"), "https://www.microsoft.com/link")
        << "legacy link upgrades HTTPS";
    EXPECT_TRUE(DeviceVerificationUrl("https://www.microsoft.com.evil.test/link").empty())
        << "reject untrusted verification URLs";
    EXPECT_TRUE(DeviceVerificationUrl("https://login.live.com@evil.test/").empty());
    auto store = auth::TokenStore::Open("java-auth-fixture");
    services::JavaLogin login("java-auth-fixture");
    std::string error;
    int prompts = 0;
    auto prompt = [&](const std::string& url, const std::string& code) {
        ++prompts;
        EXPECT_EQ(url, "https://www.microsoft.com/link") << "device prompt uses expected URL and code";
        EXPECT_EQ(code, "FIXTURE");
    };
    requests.push_back(
        {d.host, d.path, "POST", d.body,
         R"({"device_code":"fixture-code","user_code":"FIXTURE","verification_uri":"http://www.microsoft.com/link","interval":1,"expires_in":60})"});
    requests.push_back({p.host, p.path, "POST", "device_code=fixture-code", tokenResponse});
    Exchange();
    EXPECT_TRUE(login.SignIn(prompt, error)) << "Live device login reaches verified Java profile";
    EXPECT_TRUE(login.Profile().Valid());
    EXPECT_EQ(prompts, 1);
    EXPECT_TRUE(requests.empty()) << "refresh token bound to Live client";
    EXPECT_TRUE(login.HasSavedLogin());
    EXPECT_EQ(store->Refresh()->data.oauthClientId, kJavaAppId);
    requests.push_back(
        {"sessionserver.mojang.com", "/session/minecraft/join", "POST", "fixture-hash", "", 204});
    EXPECT_TRUE(JoinServer(login.Profile(), "fixture-hash", error))
        << "online session authorization remains intact";
    EXPECT_TRUE(requests.empty());
    requests.push_back({r.host, r.path, "POST", "refresh_token=fixture-refresh", tokenResponse});
    Exchange();
    EXPECT_TRUE(login.SignIn(prompt, error)) << "saved Live login refreshes without device prompt";
    EXPECT_EQ(prompts, 1);
    EXPECT_TRUE(requests.empty());
    requests.push_back(
        {r.host, r.path, "POST", "refresh_token=fixture-refresh", R"({"error":"invalid_grant"})", 400});
    requests.push_back(
        {d.host, d.path, "POST", d.body,
         R"({"device_code":"fixture-code","user_code":"FIXTURE","interval":1,"expires_in":60})"});
    requests.push_back({p.host, p.path, "POST", "device_code=fixture-code", tokenResponse});
    Exchange();
    EXPECT_TRUE(login.SignIn(prompt, error)) << "expired saved login requests new device authorization";
    EXPECT_EQ(prompts, 2);
    EXPECT_TRUE(requests.empty());
    store->Publish([&](auth::State& s) {
        s.data.oauthClientId = "12345678-abcd-1234-1234-0123456789ab";
        s.data.refreshToken = "old-application-token";
    });
    EXPECT_FALSE(login.HasSavedLogin()) << "old application refresh token cannot be reused";
    EXPECT_FALSE(login.SignInSaved(error)) << "old application token is never transmitted";
    EXPECT_TRUE(requests.empty());
    requests.push_back(
        {d.host, d.path, "POST", d.body,
         R"({"device_code":"fixture-code","user_code":"FIXTURE","interval":1,"expires_in":60})"});
    requests.push_back({p.host, p.path, "POST", "device_code=fixture-code", tokenResponse});
    Exchange();
    EXPECT_TRUE(login.SignIn(prompt, error)) << "old login migrates by fresh device authorization";
    EXPECT_EQ(prompts, 3);
    EXPECT_TRUE(login.HasSavedLogin());
    EXPECT_TRUE(requests.empty());
    requests.push_back({r.host, r.path, "POST", "refresh_token=fixture-refresh", tokenResponse});
    Exchange(false);
    services::JavaLogin unowned("java-auth-fixture");
    EXPECT_FALSE(unowned.SignIn(prompt, error)) << "ownership enforced before creating profile";
    EXPECT_FALSE(unowned.Profile().Valid());
    EXPECT_THAT(error, testing::HasSubstr("entitlement"));
    EXPECT_TRUE(requests.empty());
}

TEST(Java189Oauth, KeepsTheSession) {
    const auto store = auth::TokenStore::Open("java-session-fixture");
    store->Publish([](auth::State& state) {
        state.data.oauthClientId = java::kJavaAppId;
        state.data.refreshToken = "fixture-refresh";
    });
    const auto signIn = [](std::string& error) {
        services::JavaLogin login("java-session-fixture");
        const bool ok = login.SignInSaved(error);
        EXPECT_EQ(ok, login.Profile().Valid());
        EXPECT_TRUE(requests.empty()) << "every expected request was made";
        return ok;
    };
    const auto refresh = [] {
        requests.push_back(
            {"login.live.com", "/oauth20_token.srf", "POST", "refresh_token=fixture-refresh", tokenResponse});
    };
    std::string error;
    refresh();
    Exchange(true, true);
    EXPECT_TRUE(signIn(error));

    ProfileRequest();
    EXPECT_TRUE(signIn(error)) << "the next join only asks for the profile";
    ProfileRequest(429);
    EXPECT_TRUE(signIn(error)) << "a refused profile does not stop the join";
    EXPECT_TRUE(error.empty());

    ProfileRequest(401);
    refresh();
    Exchange(true, true);
    EXPECT_TRUE(signIn(error)) << "a session that ended early is replaced";

    store->Publish([](auth::State& state) {
        for (auto& [name, token] : state.data.xsts)
            token.notAfter = 1;
    });
    refresh();
    requests.push_back({"user.auth.xboxlive.com", "/user/authenticate", "POST", "", "{}", 429});
    EXPECT_FALSE(signIn(error)) << "an old session is not used";
    EXPECT_THAT(error, testing::HasSubstr("Wait a few minutes"));
}
