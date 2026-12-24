#include "server/vanilla/BedrockData.hpp"

#include "util/Json.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>

namespace perlin::server::bedrock_embedded {
    extern const unsigned char items_json[];
    extern const std::size_t items_json_size;
    extern const unsigned char item_components_bin[];
    extern const std::size_t item_components_bin_size;
    extern const unsigned char block_properties_bin[];
    extern const std::size_t block_properties_bin_size;
}

namespace perlin::server {
    namespace {
        // A count, then each name (2-byte length) with its network NBT (4-byte length).
        bool ParseBlobs(std::span<const uint8_t> data, std::vector<NamedNbt>& out) {
            size_t at = 0;
            const auto take = [&](void* dst, size_t n) {
                if (at + n > data.size())
                    return false;
                std::memcpy(dst, data.data() + at, n);
                at += n;
                return true;
            };
            uint32_t count = 0;
            if (!take(&count, 4))
                return false;
            out.clear();
            out.reserve(count);
            for (uint32_t i = 0; i < count; i++) {
                uint16_t nameLen = 0;
                uint32_t nbtLen = 0;
                NamedNbt entry;
                if (!take(&nameLen, 2))
                    return false;
                entry.name.resize(nameLen);
                if (!take(entry.name.data(), nameLen) || !take(&nbtLen, 4))
                    return false;
                entry.nbt.resize(nbtLen);
                if (!take(entry.nbt.data(), nbtLen))
                    return false;
                out.push_back(std::move(entry));
            }
            return true;
        }

        bool ParseItems(const std::string& text, std::vector<CatalogItem>& out) {
            const auto document = json::Document::Parse(text);
            const json::View root = json::Root(document);
            if (!root.isArray())
                return false;
            out.clear();
            for (const json::View e : root.items()) {
                CatalogItem item;
                item.name = e[0].str();
                item.networkId = static_cast<int16_t>(e[1].int64());
                item.version = static_cast<int32_t>(e[2].int64());
                item.componentBased = e[3].int64() != 0;
                item.maxStack = static_cast<int>(std::clamp<int64_t>(e[4].int64(0), 0, 255));
                item.maxDurability = static_cast<int>(std::clamp<int64_t>(e[5].int64(-1), -1, 65535));
                if (!item.name.empty())
                    out.push_back(std::move(item));
            }
            return !out.empty();
        }
    }

    BedrockData& BedrockData::Instance() {
        static BedrockData data;
        return data;
    }

    bool BedrockData::Load(std::string& error) {
        using namespace bedrock_embedded;
        if (!items.empty())
            return true;
        const std::string text(reinterpret_cast<const char*>(items_json), items_json_size);
        if (!ParseBlobs({item_components_bin, item_components_bin_size}, itemComponents) ||
            !ParseBlobs({block_properties_bin, block_properties_bin_size}, blockProperties) ||
            !ParseItems(text, items)) {
            error = "the built-in item data is damaged";
            return false;
        }
        return true;
    }
}
