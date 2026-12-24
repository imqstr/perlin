#include "../support/SavedEnvironment.hpp"
#include "../support/TempDirectory.hpp"
#include "client/systems/multiplayer/DefaultSkinGeometry.hpp"
#include "client/systems/multiplayer/DeviceProfile.hpp"
#include "client/systems/multiplayer/bedrock/Login.hpp"
#include "network/bedrock/ClientIdentity.hpp"
#include "network/bedrock/LoginBuilder.hpp"
#include "network/bedrock/LoginClaims.hpp"
#include "util/EnvVar.hpp"
#include "util/Json.hpp"
#include "util/ServerAddress.hpp"
#include "util/SystemInfo.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <fstream>

using namespace perlin;

namespace {
    constexpr const char* kDevice = "0123456789ab4def8123456789abcdef";
    constexpr int64_t kClientRandom = -8000000000000000001;

    LoadedSkin TinySkin(bool slim) {
        LoadedSkin skin;
        skin.skinRgba = {1, 2, 3, 255};
        skin.skinWidth = skin.skinHeight = 1;
        skin.skinId = "test";
        skin.perlinBadge = true;
        skin.slimArms = slim;
        return skin;
    }

    struct Wire {
        std::string identity, header, payload;
        bool signedByUs = false;
    };

    // Encodes the packet and takes it apart the way a server does.
    Wire Send(int protocol, const std::string& nonce = {}, bool slim = false) {
        const test::SavedEnvironment environment{"PERLIN_DATA_DIR"};
        const test::TempDirectory data;
        env::Set("PERLIN_DATA_DIR", data.Path().string());
        std::ofstream(data.Path() / "device.json")
            << "{\"id\":\"" << kDevice << "\",\"clientRandomId\":\"" << kClientRandom << "\"}\n";
        ClientIdentity identity;
        identity.SetMultiplayerToken("a.b.c", "issuer");
        std::string error;
        const auto login = bedrock::BuildOfflineLogin(
            protocol, "Tester", "1.26.70", "https://play.example.com:19132:19132", identity, 32,
            InputDevice::Mouse, TinySkin(slim), nullptr, nonce, "", error);
        EXPECT_TRUE(login) << error;
        if (!login)
            return {};
        std::vector<uint8_t> bytes;
        EXPECT_TRUE(net::EncodeChecked(*login, bytes));

        size_t at = 0;
        const auto byte = [&] {
            return at < bytes.size() ? static_cast<uint32_t>(bytes[at++]) : 0u;
        };
        uint32_t version = 0;
        for (int i = 0; i < 4; ++i)
            version = version << 8 | byte();
        EXPECT_EQ(version, static_cast<uint32_t>(protocol));
        size_t length = 0;
        for (int shift = 0;; shift += 7) {
            const uint32_t b = byte();
            length |= static_cast<size_t>(b & 0x7f) << shift;
            if (!(b & 0x80))
                break;
        }
        EXPECT_EQ(length, bytes.size() - at);
        const auto text = [&] {
            size_t size = 0;
            for (int i = 0; i < 4; ++i)
                size |= static_cast<size_t>(byte()) << (8 * i);
            const size_t start = std::min(at, bytes.size());
            at = std::min(start + size, bytes.size());
            return std::string(bytes.begin() + static_cast<std::ptrdiff_t>(start),
                               bytes.begin() + static_cast<std::ptrdiff_t>(at));
        };
        Wire wire{text()};
        const std::string client = text();
        EXPECT_EQ(at, bytes.size());
        if (const auto token = es384::SplitToken(client)) {
            wire.header = token->header;
            wire.payload = token->payload;
            wire.signedByUs = es384::Verify(identity.Key().get(), token->signedText, token->signature);
        }
        EXPECT_EQ(wire.header, "{\"alg\":\"ES384\",\"x5u\":\"" + identity.PublicKeyB64() + "\"}\n");
        return wire;
    }

    std::vector<std::string> Keys(const std::string& text) {
        std::vector<std::string> keys;
        if (const auto document = json::Document::Parse(text))
            for (const auto& member : document->root().members())
                keys.push_back(member.key);
        return keys;
    }
}

TEST(LoginPacket, WritesTheClientDataLikeTheGame) {
    const Wire wire = Send(2259);
    EXPECT_TRUE(wire.signedByUs);
    EXPECT_EQ(wire.identity, "{\"AuthenticationType\":2,\"Token\":\"a.b.c\"}\n");

    const auto os = CurrentDeviceOs();
    const std::string machine = sysinfo::MachineId();
    const std::string device = machine.empty() ? kDevice : HashMachineId(machine);
    const auto number = [](auto value) {
        return std::to_string(static_cast<int>(value));
    };
    const std::string expected =
        "{\"AnimatedImageData\":[],\"ArmSize\":\"wide\",\"CapeData\":\"\",\"CapeId\":\"\","
        "\"CapeImageHeight\":0,\"CapeImageWidth\":0,\"CapeOnClassicSkin\":false,"
        "\"ClientEditorConnectionIntent\":0,\"ClientIsEditorCapable\":false,"
        "\"ClientRandomId\":-8000000000000000001,\"CompatibleWithClientSideChunkGen\":false,"
        "\"CurrentInputMode\":1,\"DefaultInputMode\":" +
        number(DefaultInput(ClassOf(os))) + ",\"DeviceId\":\"" + device + "\",\"DeviceModel\":\"" +
        sysinfo::DeviceModel() + "\",\"DeviceOS\":" + number(os) +
        ",\"FilterProfanity\":false,\"GameVersion\":\"1.26.70\",\"GraphicsMode\":1,\"GuiScale\":0,"
        "\"LanguageCode\":\"en_US\",\"MaxViewDistance\":32,\"MemoryTier\":" +
        number(MemoryTier(sysinfo::TotalMemory())) +
        ",\"OverrideSkin\":false,\"PersonaPieces\":[],\"PersonaSkin\":false,\"PieceTintColors\":[],"
        "\"PlatformOfflineId\":\"\",\"PlatformOnlineId\":\"\",\"PlatformType\":" +
        number(ClassOf(os)) + ",\"PremiumSkin\":false,\"ProfileHash\":\"\",\"SelfSignedId\":\"" +
        DeriveSelfSignedId(kClientRandom, device) +
        "\","
        "\"ServerAddress\":\"https://play.example.com:19132:19132\",\"SkinAnimationData\":\"\","
        "\"SkinColor\":\"#0\",\"SkinData\":\"AQID/w==\",\"SkinGeometryData\":\"" +
        kDefaultSkinGeometryB64 +
        "\",\"SkinGeometryDataEngineVersion\":\"MC4wLjA=\",\"SkinId\":\"Perlin_aaaaaaaa-7b21-4637-9b63-8ad63622ef01.test\","
        "\"SkinImageHeight\":1,\"SkinImageWidth\":1,\"SkinResourcePatch\":"
        "\"ewogICAiZ2VvbWV0cnkiIDogewogICAgICAiZGVmYXVsdCIgOiAiZ2VvbWV0cnkuaHVtYW5vaWQuY3VzdG9tIgogICB9Cn0K"
        "\",\"ThirdPartyName\":\"Tester\",\"TrustedSkin\":false,\"UIProfile\":0}\n";
    EXPECT_EQ(wire.payload, expected);
}

TEST(LoginPacket, DerivesTheSelfSignedIdLikeTheGame) {
    EXPECT_EQ(DeriveSelfSignedId(kClientRandom, kDevice), "7529a1e6-7515-3f72-935a-d3fca8c65688");
}

TEST(LoginPacket, SortsTheKeysAndSendsANonceOnlyWhenTheHostGaveOne) {
    const auto without = Keys(Send(2259).payload);
    const auto with = Keys(Send(2259, "nonce").payload);
    EXPECT_TRUE(std::ranges::is_sorted(without));
    EXPECT_TRUE(std::ranges::is_sorted(with));
    EXPECT_FALSE(std::ranges::contains(without, "Nonce"));
    EXPECT_TRUE(std::ranges::contains(with, "Nonce"));
    EXPECT_EQ(with.size(), without.size() + 1);
}

TEST(LoginPacket, KeepsTheKeysThatOlderVersionsSent) {
    const auto keys = [](int protocol) {
        return Keys(Send(protocol).payload);
    };
    EXPECT_FALSE(std::ranges::contains(keys(2225), "PlayFabId"));
    EXPECT_TRUE(std::ranges::contains(keys(2193), "PlayFabId"));
    EXPECT_FALSE(std::ranges::contains(keys(2193), "ThirdPartyNameOnly"));
    EXPECT_TRUE(std::ranges::contains(keys(2168), "ThirdPartyNameOnly"));
}

TEST(LoginPacket, NamesTheModelOfASlimSkinInTheResourcePatch) {
    const auto payload = json::Document::Parse(Send(2259, {}, true).payload);
    ASSERT_TRUE(payload);
    EXPECT_EQ(payload->root()["ArmSize"].str(), "wide");
    const auto patch = json::Document::Parse(B64UrlDecode(payload->root()["SkinResourcePatch"].str()));
    ASSERT_TRUE(patch);
    EXPECT_EQ(patch->root()["geometry"]["default"].str(), "geometry.humanoid.customSlim");
    const auto geometry = json::Document::Parse(B64UrlDecode(payload->root()["SkinGeometryData"].str()));
    ASSERT_TRUE(geometry);
    EXPECT_EQ(geometry->root()["minecraft:geometry"].size(), 3);
}

TEST(LoginPacket, NamesTheSignalingServerByItsUrl) {
    EXPECT_EQ(SignalingUrl("play.example.com", {19132, 0, true, false}), "https://play.example.com:19132");
    EXPECT_EQ(SignalingUrl("play.example.com", {443, 0, true, false}), "https://play.example.com:443");
    EXPECT_EQ(SignalingUrl("127.0.0.1", {19133, 0, false, false}), "http://127.0.0.1:19133");
    EXPECT_EQ(SignalingUrl("::1", {19132, 0, false, false}), "http://[::1]:19132");
}
