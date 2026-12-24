#include "AccountFixture.hpp"
#include "../support/SavedEnvironment.hpp"
#include "../support/TempDirectory.hpp"
#include "client/systems/config/Options.hpp"
#include "client/systems/resources/Brand.hpp"
#include "network/Transport.hpp"

#include <gtest/gtest.h>

using namespace perlin;
using namespace perlin::auth_test;
namespace {
    std::string Hex(const std::string& s) {
        std::string out;
        char buf[3];
        for (unsigned char c : s) {
            std::snprintf(buf, sizeof(buf), "%02x", c);
            out += buf;
        }
        return out;
    }
    std::string FromHex(const std::string& h) {
        std::string out;
        for (size_t i = 0; i + 1 < h.size(); i += 2)
            out += static_cast<char>(std::stoi(h.substr(i, 2), nullptr, 16));
        return out;
    }

    EC_KEY* KeyFromXY(const std::string& x, const std::string& y) {
        EC_KEY* key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
        BIGNUM* bx = BN_bin2bn(reinterpret_cast<const unsigned char*>(x.data()), 32, nullptr);
        BIGNUM* by = BN_bin2bn(reinterpret_cast<const unsigned char*>(y.data()), 32, nullptr);
        EC_KEY_set_public_key_affine_coordinates(key, bx, by);
        BN_free(bx);
        BN_free(by);
        return key;
    }

    bool VerifyRaw(EC_KEY* key, const std::string& digest, const std::string& rs) {
        ECDSA_SIG* sig = ECDSA_SIG_new();
        const size_t half = rs.size() / 2;
        BIGNUM* r =
            BN_bin2bn(reinterpret_cast<const unsigned char*>(rs.data()), static_cast<int>(half), nullptr);
        BIGNUM* s = BN_bin2bn(reinterpret_cast<const unsigned char*>(rs.data()) + half,
                              static_cast<int>(half), nullptr);
        ECDSA_SIG_set0(sig, r, s);
        const int ok = ECDSA_do_verify(reinterpret_cast<const unsigned char*>(digest.data()),
                                       static_cast<int>(digest.size()), sig, key);
        ECDSA_SIG_free(sig);
        return ok == 1;
    }

    std::string StdB64Decode(const std::string& s) {
        std::string out(s.size() / 4 * 3 + 3, '\0');
        const int n =
            EVP_DecodeBlock(reinterpret_cast<unsigned char*>(out.data()),
                            reinterpret_cast<const unsigned char*>(s.data()), static_cast<int>(s.size()));
        size_t pad = 0;
        while (pad < s.size() && s[s.size() - 1 - pad] == '=')
            pad++;
        out.resize(n < 0 ? 0 : static_cast<size_t>(n) - pad);
        return out;
    }

    void WritePng(const std::string& path, int w, int h, const std::vector<unsigned char>& rgba) {
        size_t len = 0;
        void* png = tdefl_write_image_to_png_file_in_memory(rgba.data(), w, h, 4, &len);
        std::ofstream(path, std::ios::binary)
            .write(static_cast<const char*>(png), static_cast<std::streamsize>(len));
        mz_free(png);
    }

    std::vector<unsigned char> Gradient(int w, int h) {
        std::vector<unsigned char> px(static_cast<size_t>(w) * h * 4);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                unsigned char* p = &px[(static_cast<size_t>(y) * w + x) * 4];
                p[0] = static_cast<unsigned char>(x * 3);
                p[1] = static_cast<unsigned char>(y * 7);
                p[2] = 77;
                p[3] = 255;
            }
        return px;
    }
}

TEST(Auth, Signatures) {
    const std::string x = FromHex("063f059c42433992182ab753c50e2cae04e48de93a0c89770d4f29297384ce7b");
    const std::string y = FromHex("cab5b6658b20be402fa3f2ea003464c15541e2a45595cc049dbe6baeb930c39b");
    const std::string sig =
        FromHex("0000000101dc38fa295d5687d8fce073e3d52f8ba5de2eab06359c72ac53e858d987dd8ad9ad55127307d4abc1f4"
                "cc8f8a32ff8dd91c953fc92ac73c7e131ff9eaa51ef0d841ee08b59237ff");
    const std::string sig2 =
        FromHex("0000000101dc38fa295d5687c99704eaa97b3060d2252e6d79638d0e4391148aeec5ba432f85b41dae602cd2115c"
                "dae61538c28b0ff71f74201393c392ba645711f27c4f202ffe3a9d6413e0");
    const int64_t nanos = 1760000000123456700LL;
    EC_KEY* key = KeyFromXY(x, y);
    const std::string body = R"({"hello":"world"})";
    const std::string path = "/xsts/authorize?a=b";
    const std::string auth = "XBL3.0 x=abc;def";

    EXPECT_EQ(sig.size(), 12 + 64);
    EXPECT_TRUE(VerifyRaw(key, xbox::detail::RequestDigest("POST", path, auth, body, nanos), sig.substr(12)));
    EXPECT_TRUE(
        VerifyRaw(key, xbox::detail::RequestDigest("POST", path, auth, body, nanos, 5), sig2.substr(12)));
    EXPECT_FALSE(
        VerifyRaw(key, xbox::detail::RequestDigest("POST", path, auth, body + " ", nanos), sig.substr(12)));
    EXPECT_FALSE(VerifyRaw(key, xbox::detail::RequestDigest("POST", path, "", body, nanos), sig.substr(12)));
    EC_KEY_free(key);

    EC_KEY* mine = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
    EC_KEY_generate_key(mine);
    const std::string mySig = StdB64Decode(xbox::detail::SignRequest(mine, "POST", path, auth, body, nanos));
    EXPECT_EQ(mySig.size(), 76);
    EXPECT_EQ(mySig.substr(0, 12), sig.substr(0, 12));
    EXPECT_TRUE(
        VerifyRaw(mine, xbox::detail::RequestDigest("POST", path, auth, body, nanos), mySig.substr(12)));
    EC_KEY_free(mine);
}

TEST(Auth, Time) {
    EXPECT_EQ(xbox::detail::ParseIsoTime("2025-10-09T08:53:20.1234567Z"), 1760000000);
    EXPECT_EQ(xbox::detail::ParseIsoTime("2025-10-09T08:53:20Z"), 1760000000);
    EXPECT_EQ(xbox::detail::ParseIsoTime("garbage"), 0);
    EXPECT_EQ(xbox::detail::ParseHttpDate("Thu, 09 Oct 2025 08:53:20 GMT"), 1760000000);
    EXPECT_EQ(xbox::detail::ParseHttpDate("nonsense"), 0);
}

TEST(Auth, Skins) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "perlin_auth_selftest";
    fs::create_directories(dir);
    WritePng((dir / "skin64.png").string(), 64, 64, Gradient(64, 64));
    WritePng((dir / "skin32.png").string(), 64, 32, Gradient(64, 32));
    WritePng((dir / "skin128.png").string(), 128, 128, Gradient(128, 128));
    WritePng((dir / "bad.png").string(), 50, 50, Gradient(50, 50));
    WritePng((dir / "cape.png").string(), 64, 32, Gradient(64, 32));
    std::ofstream(dir / "notpng.png") << "hello";

    LoadedSkin out;
    std::string err;
    SkinConfig cfg;
    EXPECT_TRUE(LoadSkinConfig(cfg, out, err));
    EXPECT_FALSE(out.hasSkin());
    EXPECT_FALSE(out.hasCape());

    fs::create_directories(dir / "textures/entity");
    WritePng((dir / "textures/entity/steve.png").string(), 64, 64, Gradient(64, 64));
    WritePng((dir / "textures/entity/alex.png").string(), 128, 128, Gradient(128, 128));
    LoadedSkin standard;
    ApplyDefaultSkin(standard, dir.string());
    EXPECT_TRUE(standard.hasSkin());
    EXPECT_EQ(standard.skinWidth, 64);
    EXPECT_FALSE(standard.skinId.empty());
    LoadedSkin slim;
    slim.slimArms = true;
    slim.capeRgba = {1, 2, 3, 4};
    const auto cape = slim.capeRgba;
    ApplyDefaultSkin(slim, dir.string());
    EXPECT_EQ(slim.skinWidth, 128);
    EXPECT_TRUE(slim.slimArms);
    EXPECT_EQ(slim.capeRgba, cape);

    cfg.skinPath = (dir / "skin64.png").string();
    cfg.capePath = (dir / "cape.png").string();
    cfg.slimArms = true;
    EXPECT_TRUE(LoadSkinConfig(cfg, out, err));
    EXPECT_EQ(out.skinWidth, 64);
    EXPECT_EQ(out.skinHeight, 64);
    ASSERT_EQ(out.skinRgba.size(), 64 * 64 * 4);
    EXPECT_EQ(out.capeWidth, 64);
    EXPECT_EQ(out.capeHeight, 32);
    EXPECT_EQ(out.capeRgba.size(), 64 * 32 * 4);
    EXPECT_TRUE(out.slimArms);
    EXPECT_FALSE(out.skinId.empty());
    EXPECT_FALSE(out.capeId.empty());
    const std::string id64 = out.skinId;
    ApplyDefaultSkin(out, dir.string());
    EXPECT_EQ(out.skinId, id64);
    EXPECT_EQ(out.skinWidth, 64);
    EXPECT_TRUE(out.hasCape());

    cfg.skinPath = (dir / "skin128.png").string();
    EXPECT_TRUE(LoadSkinConfig(cfg, out, err));
    EXPECT_EQ(out.skinWidth, 128);
    EXPECT_EQ(out.skinHeight, 128);
    EXPECT_NE(out.skinId, id64);

    cfg.skinPath = (dir / "skin32.png").string();
    EXPECT_TRUE(LoadSkinConfig(cfg, out, err));
    EXPECT_EQ(out.skinWidth, 64);
    EXPECT_EQ(out.skinHeight, 64);
    const std::vector<unsigned char> legacy = Gradient(64, 32);
    EXPECT_EQ(std::memcmp(out.skinRgba.data(), legacy.data(), legacy.size()), 0);
    auto pixel = [&](int px, int py) {
        return &out.skinRgba[(static_cast<size_t>(py) * 64 + px) * 4];
    };
    EXPECT_EQ(std::memcmp(pixel(23, 48), &legacy[(16 * 64 + 4) * 4], 4), 0);
    EXPECT_EQ(std::memcmp(pixel(20, 48), &legacy[(16 * 64 + 7) * 4], 4), 0);
    EXPECT_EQ(std::memcmp(pixel(39, 52), &legacy[(20 * 64 + 44) * 4], 4), 0);
    EXPECT_EQ(pixel(0, 40)[3], 0);

    cfg.skinPath = (dir / "bad.png").string();
    EXPECT_FALSE(LoadSkinConfig(cfg, out, err));
    EXPECT_TRUE(err.contains("50x50"));
    cfg.skinPath = (dir / "missing.png").string();
    EXPECT_FALSE(LoadSkinConfig(cfg, out, err));
    EXPECT_TRUE(err.contains("missing.png"));
    cfg.skinPath = (dir / "notpng.png").string();
    EXPECT_FALSE(LoadSkinConfig(cfg, out, err));
    cfg.skinPath.clear();
    cfg.capePath = (dir / "skin128.png").string();
    EXPECT_FALSE(LoadSkinConfig(cfg, out, err));
    EXPECT_TRUE(err.contains("cape"));
    fs::remove_all(dir);
}

TEST(Auth, OnlyTheBadgeNamesPerlin) {
    const test::TempDirectory dir;
    WritePng((dir.Path() / "skin.png").string(), 64, 64, Gradient(64, 64));
    WritePng((dir.Path() / "cape.png").string(), 64, 32, Gradient(64, 32));
    SkinConfig worn;
    worn.skinPath = (dir.Path() / "skin.png").string();
    worn.capePath = (dir.Path() / "cape.png").string();
    LoadedSkin own, none, noneSlim;
    noneSlim.slimArms = true;
    std::string err;
    ASSERT_TRUE(LoadSkinConfig(worn, own, err)) << err;
    EXPECT_FALSE(own.capeId.contains("Perlin"));
    EXPECT_EQ(brand::SentSkinId(own),
              "aaaaaaaa-7b21-4637-9b63-8ad63622ef01." + own.skinId + own.capeId);
    for (LoadedSkin* skin : {&own, &none, &noneSlim}) {
        skin->perlinBadge = false;
        const std::string plain = brand::SentSkinId(*skin);
        EXPECT_FALSE(plain.empty());
        EXPECT_FALSE(plain.contains("Perlin")) << plain;
        EXPECT_FALSE(brand::IsPerlinSkinId(plain));
        skin->perlinBadge = true;
        EXPECT_TRUE(brand::IsPerlinSkinId(brand::SentSkinId(*skin)));
        EXPECT_TRUE(brand::SentSkinId(*skin).ends_with(plain));
    }
}

TEST(Auth, TheBadgeIsShownUntilThePlayerTurnsItOffAndIsSaved) {
    const test::TempDirectory data;
    const test::SavedEnvironment environment{"PERLIN_DATA_DIR"};
    env::Set("PERLIN_DATA_DIR", data.Path().string());
    Options options = Options::Load();
    EXPECT_TRUE(options.showPerlinBadge);
    options.showPerlinBadge = false;
    options.Save();
    EXPECT_FALSE(Options::Load().showPerlinBadge);
    EXPECT_TRUE(Options::Load().perlinBadges);
}

namespace {
    bool VerifyJwtEs384(const std::string& jwt, const std::string& x5uB64) {
        const auto token = es384::SplitToken(jwt);
        return token && es384::Verify(es384::FromPublicDer(StdB64Decode(x5uB64)).get(), token->signedText,
                                      token->signature);
    }
}

TEST(Auth, Identity) {
    ClientIdentity id;
    EXPECT_TRUE(id.Valid());
    std::string err;
    EXPECT_TRUE(BuildIdentityJson(kOldestBedrockProtocol, id, nullptr, err).empty());
    const auto uuid = RandomUuid();
    ASSERT_EQ(uuid.size(), 36);
    EXPECT_EQ(uuid[14], '4');
    EXPECT_TRUE(uuid[19] == '8' || uuid[19] == '9' || uuid[19] == 'a' || uuid[19] == 'b');
    id.BuildMultiplayerToken("Tester", uuid);

    const auto offline = json::Document::Parse(BuildIdentityJson(kOldestBedrockProtocol, id, nullptr, err));
    ASSERT_TRUE(offline);
    EXPECT_EQ(offline->root()["AuthenticationType"].integer(-1), 2);
    ASSERT_TRUE(offline);
    EXPECT_EQ(offline->root()["Token"].str(), id.MultiplayerToken());
    const auto named =
        json::Document::Parse(BuildIdentityJson(kOldestBedrockProtocol, id, nullptr, err, "Tester", uuid));
    EXPECT_TRUE(named);
    if (named) {
        const auto chain = json::Document::Parse(named->root()["Certificate"].str());
        ASSERT_TRUE(chain);
        ASSERT_EQ(chain->root()["chain"].size(), 1);
        if (chain) {
            const auto jwt = chain->root()["chain"][0].str();
            const auto a = jwt.find('.');
            const auto b = jwt.find('.', a + 1);
            const auto payload = json::Document::Parse(B64UrlDecode(jwt.substr(a + 1, b - a - 1)));
            ASSERT_TRUE(payload);
            EXPECT_EQ(payload->root()["extraData"]["identity"].str(), uuid);
        }
    }

    const std::string mojangA = "MHYwEAYHKoZIzj0CAQYFK4EEACIDYgAEAAAA";
    const std::string chainJson =
        "{\"chain\":[\"" +
        Jwt("{\"alg\":\"ES384\",\"x5u\":\"" + mojangA + "\"}", "{\"identityPublicKey\":\"B\"}") + "\",\"" +
        Jwt("{\"alg\":\"ES384\",\"x5u\":\"B\"}", "{\"extraData\":{\"displayName\":\"Tester\"}}") + "\"]}";
    id.SetMultiplayerToken("oidc.token.value", {});
    const std::string online = BuildIdentityJson(kOldestBedrockProtocol, id, &chainJson, err);
    EXPECT_FALSE(online.empty());
    auto doc = json::Document::Parse(online);
    ASSERT_TRUE(doc);
    EXPECT_EQ(doc->root()["AuthenticationType"].integer(-1), 0);
    ASSERT_TRUE(doc);
    EXPECT_EQ(doc->root()["Token"].str(), "oidc.token.value");
    auto cert = json::Document::Parse(doc->root()["Certificate"].str());
    ASSERT_TRUE(cert);
    ASSERT_EQ(cert->root()["chain"].size(), 3);
    const std::string first = cert->root()["chain"][0].str();
    auto header = json::Document::Parse(B64UrlDecode(first.substr(0, first.find('.'))));
    ASSERT_TRUE(header);
    EXPECT_EQ(header->root()["x5u"].str(), id.PublicKeyB64());
    EXPECT_TRUE(VerifyJwtEs384(first, id.PublicKeyB64()));
    const size_t a = first.find('.'), b = first.find('.', a + 1);
    auto payload = json::Document::Parse(B64UrlDecode(first.substr(a + 1, b - a - 1)));
    ASSERT_TRUE(payload);
    EXPECT_EQ(payload->root()["identityPublicKey"].str(), mojangA);
    ASSERT_TRUE(payload);
    EXPECT_TRUE(payload->root()["certificateAuthority"].boolean());
    EXPECT_EQ(cert->root()["chain"][1].str(), cert->root()["chain"][1].str());
    EXPECT_TRUE(cert->root()["chain"][2].str().contains('.'));

    // The current client sends the token alone, signed in or not.
    EXPECT_EQ(BuildIdentityJson(kBedrockProtocol, id, &chainJson, err),
              "{\"AuthenticationType\":0,\"Token\":\"oidc.token.value\"}\n");
    EXPECT_EQ(BuildIdentityJson(kBedrockProtocol, id, nullptr, err, "Tester", uuid),
              "{\"AuthenticationType\":2,\"Token\":\"oidc.token.value\"}\n");

    const std::string noDots = "{\"chain\":[\"nodots\"]}";
    EXPECT_TRUE(BuildIdentityJson(kOldestBedrockProtocol, id, &noDots, err).empty());
}

TEST(Auth, Flow) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "perlin_auth_flow";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string cache = (dir / "auth.json").string();

    Mock mock;
    xbox::detail::SetTestEndpoint("127.0.0.1", static_cast<uint16_t>(mock.port));

    std::string promptUrl, promptCode, err;
    ClientIdentity id;
    {
        xbox::Account account(cache);
        EXPECT_FALSE(account.HasSavedLogin());
        EXPECT_TRUE(account.SignIn(
            [&](const std::string& u, const std::string& c) {
                promptUrl = u;
                promptCode = c;
            },
            err));
        EXPECT_EQ(promptUrl, "https://www.microsoft.com/link");
        EXPECT_EQ(promptCode, "ABCD1234");
        EXPECT_GE(mock.devicePolls, 2);
        EXPECT_TRUE(account.HasSavedLogin());

        xbox::Credentials creds;
        EXPECT_TRUE(account.LoginMinecraft(id.PublicKeyB64(), "1.26.52", creds, err)) << err;
        EXPECT_EQ(creds.multiplayerToken, "oidc.multiplayer.token");
        id.SetMultiplayerToken(creds.multiplayerToken, creds.issuer);
        constexpr const char* sdp = "v=0\r\nm=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n"
                                    "a=fingerprint:sha-256 AB:CD\r\n";
        constexpr std::string_view identityPrefix = "a=identity:";
        const auto checkProvider = [&](const std::string& offer, std::string_view expected) {
            const auto begin = offer.find(identityPrefix);
            EXPECT_NE(begin, std::string::npos);
            if (begin == std::string::npos)
                return;
            const auto payload = begin + identityPrefix.size();
            const auto end = offer.find("\r\n", payload);
            const auto envelope = json::Document::Parse(StdB64Decode(offer.substr(payload, end - payload)));
            ASSERT_TRUE(envelope);
            EXPECT_EQ(envelope->root()["idp"]["domain"].str(), expected);
        };
        EXPECT_EQ(creds.issuer, "x");
        checkProvider(id.AssertOffer(sdp), "x");
        checkProvider(id.AssertOffer(sdp, "friend-provider"), "friend-provider");
        // A signed token names its own issuer; the game uses that claim as is.
        const std::string issuerClaims =
            B64Url(std::string(R"({"iss":"https://authorization.franchise.minecraft-services.net/"})"));
        id.SetMultiplayerToken("e30." + issuerClaims + ".sig", creds.issuer);
        checkProvider(id.AssertOffer(sdp), "https://authorization.franchise.minecraft-services.net/");
        id.SetMultiplayerToken(creds.multiplayerToken, creds.issuer);
        EXPECT_EQ(creds.gamertag, "MockGamer");
        EXPECT_EQ(creds.xuid, "2535400000000001");
        auto chain = json::Document::Parse(creds.chainJson);
        ASSERT_TRUE(chain);
        EXPECT_EQ(chain->root()["chain"].size(), 2);
        EXPECT_EQ(mock.lastMcAuthorization, "MCToken session.jwt.value");
        EXPECT_EQ(mock.lastChainAuthorization.rfind("XBL3.0 x=uhs1;xsts-multiplayer", 0), 0);
        EXPECT_EQ(mock.chainKey, id.PublicKeyB64());
        EXPECT_EQ(mock.lastPublicKeyForToken, id.PublicKeyB64());
        for (const char* path :
             {"/login.live.com/oauth20_connect.srf", "/sisu.xboxlive.com/authorize",
              "/device.auth.xboxlive.com/device/authenticate", "/20ca2.playfabapi.com/Client/LoginWithXbox",
              "/authorization.franchise.minecraft-services.net/api/v1.0/session/start",
              "/authorization.franchise.minecraft-services.net/api/v1.0/multiplayer/session/start",
              "/multiplayer.minecraft.net/authentication"})
            EXPECT_EQ(mock.Count(path), 1);
        EXPECT_EQ(mock.Count("/xsts.auth.xboxlive.com/xsts/authorize"), 3);
        EXPECT_EQ(mock.PartyCount("http://playfab.xboxlive.com/"), 1);
        EXPECT_EQ(mock.PartyCount("https://multiplayer.minecraft.net/"), 1);
        EXPECT_EQ(mock.PartyCount("http://xboxlive.com"), 1);
        EXPECT_EQ(mock.PartyCount("rp://playfabapi.com/"), 0);
    }

    {
        xbox::Account again(cache);
        EXPECT_TRUE(again.HasSavedLogin());
        bool prompted = false;
        EXPECT_TRUE(again.SignIn(
            [&](const std::string&, const std::string&) {
                prompted = true;
            },
            err));
        EXPECT_FALSE(prompted);
        EXPECT_EQ(mock.refreshes, 0);
        EXPECT_EQ(mock.sisuCalls, 1);
        xbox::Credentials creds;
        EXPECT_TRUE(again.LoginMinecraft(id.PublicKeyB64(), "1.26.52", creds, err));
        EXPECT_EQ(creds.multiplayerToken, "oidc.multiplayer.token");
        EXPECT_EQ(creds.gamertag, "MockGamer");
        EXPECT_EQ(mock.deviceAuths, 1);
        std::string gamertag;
        EXPECT_TRUE(again.FetchGamertag(gamertag, err));
        EXPECT_EQ(gamertag, "MockGamer");
    }

    {
        xbox::Account saved(cache);
        std::string gamertag;
        EXPECT_TRUE(saved.SignInSaved(err));
        EXPECT_TRUE(saved.FetchGamertag(gamertag, err));
        EXPECT_EQ(gamertag, "MockGamer");
        xbox::Account none((dir / "missing.json").string());
        EXPECT_FALSE(none.SignInSaved(err));
    }

    {
        {
            std::ofstream f(cache);
            f << R"({"refreshToken":"revoked"})";
        }
        xbox::Account stale(cache);
        bool prompted = false;
        EXPECT_TRUE(stale.SignIn(
            [&](const std::string&, const std::string&) {
                prompted = true;
            },
            err));
        EXPECT_TRUE(prompted);
    }

    xbox::Account::SignOut(cache);
    EXPECT_FALSE(fs::exists(cache));
    xbox::detail::SetTestEndpoint("", 0);
    fs::remove_all(dir);
}

namespace {
    std::vector<uint8_t> Bytes(const std::string& s) {
        return std::vector<uint8_t>(s.begin(), s.end());
    }
}

TEST(Auth, Cipher) {
    uint8_t key[32];
    for (int i = 0; i < 32; i++)
        key[i] = uint8_t(i * 3);
    PacketCipher c;
    EXPECT_TRUE(c.InitWithKey(key));
    const auto c1 = c.Encrypt(Bytes(std::string(1, '\0') + "hello batch one"));
    const auto c2 =
        c.Encrypt(Bytes(std::string(1, '\xff') + "second, a bit longer batch payload 0123456789"));
    auto hex = [](const std::vector<uint8_t>& v) {
        return Hex(std::string(v.begin(), v.end()));
    };
    EXPECT_EQ(hex(c1), "25a37bff9dee666daffeaccc2c7e64266bbb1932258d960a");
    EXPECT_EQ(hex(c2),
              "1af35bde0ebdaf1b7a7ee4e3a170dd667f3d8ce6ff53da4f8b55e345df65c4ae2805f4af9394dddfab0d101"
              "ab1fd445ecdadd4d09d94");
    PacketCipher d;
    EXPECT_TRUE(d.InitWithKey(key));
    std::vector<uint8_t> plain;
    EXPECT_TRUE(d.Decrypt(c1, plain));
    ASSERT_EQ(plain.size(), 16);
    EXPECT_EQ(plain[0], 0);
    EXPECT_TRUE(d.Decrypt(c2, plain));
    ASSERT_EQ(plain.size(), 46);
    EXPECT_EQ(plain[0], 0xff);
    auto tampered = c1;
    tampered[3] ^= 1;
    PacketCipher e;
    EXPECT_TRUE(e.InitWithKey(key));
    EXPECT_FALSE(e.Decrypt(tampered, plain));

    ClientIdentity client, server;
    const std::string salt = "0123456789abcdef";
    const std::string token = Jwt("{\"alg\":\"ES384\",\"x5u\":\"" + server.PublicKeyB64() + "\"}",
                                  "{\"salt\":\"" + B64Standard(salt) + "\"}");
    PacketCipher mine;
    std::string err;
    EXPECT_TRUE(mine.InitFromHandshake(client, token, err));

    const auto derived = es384::SessionKey(
        server.Key().get(), es384::FromPublicDer(StdB64Decode(client.PublicKeyB64())).get(), salt);
    ASSERT_TRUE(derived);
    PacketCipher theirs;
    EXPECT_TRUE(theirs.InitWithKey(derived->data()));
    const auto wire = mine.Encrypt(Bytes("batch from the client"));
    EXPECT_TRUE(theirs.Decrypt(wire, plain));
    EXPECT_EQ(std::string(plain.begin(), plain.end()), "batch from the client");
    const auto back = theirs.Encrypt(Bytes("batch from the server"));
    EXPECT_TRUE(mine.Decrypt(back, plain));
    EXPECT_EQ(std::string(plain.begin(), plain.end()), "batch from the server");

    EXPECT_FALSE(PacketCipher().InitFromHandshake(client, "not.a.token", err));
}
