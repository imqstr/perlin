#include "client/systems/blocks/BlockEntities.hpp"
#include "client/systems/resources/PlayerHeadTextures.hpp"
#include "network/http/Http.hpp"
#include "network/java/JavaSlot.hpp"
#include "network/java/JavaTextures.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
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
        if (!perlin::json::Value::Parse(text, result, error))
            std::abort();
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
        if (!ReadSlot(reader, slot) || reader.Remaining())
            std::abort();
        return slot;
    }
}

namespace perlin::http {
    Response Request(const std::string& host, uint16_t port, bool tls, const std::string& method,
                     const std::string& path, const std::string&, const std::string&,
                     const std::map<std::string, std::string>&, int) {
        if (host != "textures.minecraft.net" || port != 443 || !tls || method != "GET" ||
            !path.starts_with("/texture/"))
            std::abort();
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

int main() {
    using namespace perlin;
    const std::string path = "/texture/" + std::string(64, 'a');
    const std::string other = "/texture/" + std::string(64, 'b');
    const auto value = Property("http://textures.minecraft.net" + path);
    const auto value2 = Property("https://textures.minecraft.net" + other);
    const auto bad = Property("https://example.org" + path);
    const auto legacy = [&](const std::string& key, const std::string& encoded) {
        return Parse("{\"id\":\"Skull\",\"SkullType\":3,\"Rot\":7,\"" + key +
                     "\":{\"Properties\":{\"textures\":[{\"Value\":\"" + encoded + "\"}]}}}");
    };
    auto block = legacy("Owner", value);
    if (java::HeadProfileTexture(block) != path || java::DescribeSlot(Skull(value)).headTexture != path ||
        java::DescribeSlot(Skull(value2)).headTexture != other ||
        !java::DescribeSlot(Skull(bad)).headTexture.empty() ||
        !java::HeadProfileTexture(legacy("Owner", "invalid")).empty())
        return 1;
    const auto modern = Parse("{\"minecraft:profile\":{\"properties\":[{\"name\":\"textures\",\"value\":\"" +
                              value2 + "\"}]}}");
    if (java::HeadProfileTexture(modern) != other)
        return 2;
    BlockEntityStore store;
    store.Set(1, 2, 3, block);
    BlockEntity entity;
    if (!store.Get(1, 2, 3, entity) || entity.headTexture != path || entity.skullType != 3 ||
        entity.rotation != 157.5f)
        return 3;
    store.Set(1, 2, 3, legacy("Owner", value2));
    if (!store.Get(1, 2, 3, entity) || entity.headTexture != other)
        return 4;
    Texture old{64, 32, std::vector<unsigned char>(64 * 32 * 4, 255)};
    old.pixels[3] = 0;
    if (!playerheads::Normalize(old) || old.height != 64 || old.pixels[3] != 255 ||
        old.pixels[32 * 4 + 3] != 0 || old.pixels.back() != 0)
        return 5;
    Texture newer{64, 64, std::vector<unsigned char>(64 * 64 * 4, 123)};
    if (!playerheads::Normalize(newer) || newer.pixels[3] != 255 || newer.pixels[32 * 4 + 3] != 123)
        return 6;
    if (playerheads::FromItemKey("minecraft:player_head;3!head=" + path) != path)
        return 7;
    Texture fetched;
    if (playerheads::Get("/texture/../../bad", fetched))
        return 8;
    for (int i = 0; i < 200 && !playerheads::Get(path, fetched); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (fetched.width != 64 || !playerheads::Available(path) || requests != 1 ||
        playerheads::Revision() != 1 || !playerheads::Get(path, fetched) || requests != 1)
        return 9;
    std::puts("Player head profiles, NBT, texture normalization and asynchronous cache passed");
}
