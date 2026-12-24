#include "client/systems/blocks/BlockEntities.hpp"
#include "client/systems/resources/PlayerHeadTextures.hpp"
#include "network/http/Http.hpp"
#include "network/java/JavaSlot.hpp"
#include "network/java/JavaTextures.hpp"

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <thread>

namespace {
    std::atomic<int> requests{0};
    std::string Base64(std::string_view text) {
        constexpr std::string_view alphabet =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string result;
        for (size_t i = 0; i < text.size(); i += 3) {
            unsigned a = static_cast<unsigned char>(text[i]);
            unsigned b = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
            unsigned c = i + 2 < text.size() ? static_cast<unsigned char>(text[i + 2]) : 0;
            result += alphabet[a >> 2];
            result += alphabet[((a & 3) << 4) | (b >> 4)];
            result += i + 1 < text.size() ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
            result += i + 2 < text.size() ? alphabet[c & 63] : '=';
        }
        return result;
    }
    std::string Property(const std::string& url) {
        return Base64("{\"textures\":{\"SKIN\":{\"url\":\"" + url + "\"}}}");
    }
    perlin::json::Value Parse(const std::string& text) {
        perlin::json::Value result;
        std::string error;
        EXPECT_TRUE(perlin::json::Value::Parse(text, result, error));
        return result;
    }
    perlin::java::Slot Skull(const std::string& property) {
        using namespace perlin::java;
        Writer w;
        const auto str = [&](std::string_view s) {
            w.U16(static_cast<uint16_t>(s.size()));
            w.bytes.insert(w.bytes.end(), s.begin(), s.end());
        };
        w.U16(397);
        w.U8(1);
        w.U16(3);
        w.U8(10);
        str("");
        w.U8(10);
        str("SkullOwner");
        w.U8(10);
        str("Properties");
        w.U8(9);
        str("textures");
        w.U8(10);
        w.U32(1);
        w.U8(8);
        str("Value");
        str(property);
        w.U8(0);
        w.U8(0);
        w.U8(0);
        w.U8(0);
        Reader reader{w.bytes};
        Slot slot;
        EXPECT_TRUE(ReadSlot(reader, slot));
        EXPECT_FALSE(reader.Remaining());
        return slot;
    }
}

namespace perlin::http {
    Response Request(const std::string& host, uint16_t port, bool tls, const std::string& method,
                     const std::string& path, const std::string&, const std::string&,
                     const std::map<std::string, std::string>&, int) {
        EXPECT_EQ(host, "textures.minecraft.net");
        EXPECT_EQ(port, 443);
        EXPECT_TRUE(tls);
        EXPECT_EQ(method, "GET");
        EXPECT_TRUE(path.starts_with("/texture/"));
        ++requests;
        Response response;
        response.status = 200;
        response.body.assign("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16);
        response.body.resize(33, '\0');
        response.body[19] = response.body[23] = 64;
        return response;
    }
}

namespace perlin {
    bool LoadTextureMemory(const unsigned char*, size_t, Texture& texture) {
        texture = {64, 64, std::vector<unsigned char>(64 * 64 * 4, 99)};
        return true;
    }
}

class PlayerHeadProfileTest : public testing::Test {
protected:
    const std::string path = "/texture/" + std::string(64, 'a');
    const std::string other = "/texture/" + std::string(64, 'b');
    const std::string value = Property("http://textures.minecraft.net" + path);
    const std::string value2 = Property("https://textures.minecraft.net" + other);
    const std::string bad = Property("https://example.org" + path);
    auto legacy(const std::string& key, const std::string& encoded) {
        return Parse("{\"id\":\"Skull\",\"SkullType\":3,\"Rot\":7,\"" + key +
                     "\":{\"Properties\":{\"textures\":[{\"Value\":\"" + encoded + "\"}]}}}");
    }
};

TEST_F(PlayerHeadProfileTest, TexturesComeFromEveryProfileFormat) {
    using namespace perlin;
    auto block = legacy("Owner", value);
    EXPECT_EQ(java::HeadProfileTexture(block), path);
    EXPECT_EQ(java::DescribeSlot(Skull(value)).headTexture, path);
    EXPECT_EQ(java::DescribeSlot(Skull(value2)).headTexture, other);
    EXPECT_TRUE(java::DescribeSlot(Skull(bad)).headTexture.empty());
    EXPECT_TRUE(java::HeadProfileTexture(legacy("Owner", "invalid")).empty());
    const auto modern = Parse("{\"minecraft:profile\":{\"properties\":[{\"name\":\"textures\",\"value\":\"" +
                              value2 + "\"}]}}");
    EXPECT_EQ(java::HeadProfileTexture(modern), other);
}

TEST_F(PlayerHeadProfileTest, BlockEntitiesKeepTheirHead) {
    using namespace perlin;
    auto block = legacy("Owner", value);
    BlockEntityStore store;
    store.Set(1, 2, 3, block);
    BlockEntity entity;
    EXPECT_TRUE(store.Get(1, 2, 3, entity));
    EXPECT_EQ(entity.headTexture, path);
    EXPECT_EQ(entity.skullType, 3);
    EXPECT_EQ(entity.rotation, 157.5f);
    store.Set(1, 2, 3, legacy("Owner", value2));
    EXPECT_TRUE(store.Get(1, 2, 3, entity));
    EXPECT_EQ(entity.headTexture, other);
}

TEST_F(PlayerHeadProfileTest, SkinsAreNormalized) {
    using namespace perlin;
    Texture old{64, 32, std::vector<unsigned char>(64 * 32 * 4, 255)};
    old.pixels[3] = 0;
    EXPECT_TRUE(playerheads::Normalize(old));
    EXPECT_EQ(old.height, 64);
    EXPECT_EQ(old.pixels[3], 255);
    EXPECT_EQ(old.pixels[32 * 4 + 3], 0);
    EXPECT_EQ(old.pixels.back(), 0);
    Texture newer{64, 64, std::vector<unsigned char>(64 * 64 * 4, 123)};
    EXPECT_TRUE(playerheads::Normalize(newer));
    EXPECT_EQ(newer.pixels[3], 255);
    EXPECT_EQ(newer.pixels[32 * 4 + 3], 123);
    EXPECT_EQ(playerheads::FromItemKey("minecraft:player_head;3!head=" + path), path);
}

TEST_F(PlayerHeadProfileTest, DownloadsTextures) {
    using namespace perlin;
    Texture fetched;
    EXPECT_FALSE(playerheads::Get("/texture/../../bad", fetched));
    for (int i = 0; i < 200 && !playerheads::Get(path, fetched); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    EXPECT_EQ(fetched.width, 64);
    EXPECT_TRUE(playerheads::Available(path));
    EXPECT_EQ(requests, 1);
    EXPECT_EQ(playerheads::Revision(), 1);
    EXPECT_TRUE(playerheads::Get(path, fetched));
    EXPECT_EQ(requests, 1);
}
