#include "server/vanilla/BedrockData.hpp"

#include "util/FileIo.hpp"
#include "util/Json.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>
#include <string_view>
#include <unordered_map>

namespace perlin::server::bedrock_embedded {
    extern const unsigned char items_json[];
    extern const std::size_t items_json_size;
    extern const unsigned char item_components_bin[];
    extern const std::size_t item_components_bin_size;
    extern const unsigned char block_properties_bin[];
    extern const std::size_t block_properties_bin_size;
}

#ifndef PERLITE_BEDROCK_DIR
#define PERLITE_BEDROCK_DIR ""
#endif

namespace perlin::server {
    namespace fs = std::filesystem;

    namespace {
        bool ParseBlobs(std::span<const uint8_t> data, const std::string& label, std::vector<NamedNbt>& out,
                        std::string& error) {
            size_t at = 0;
            const auto take = [&](void* dst, size_t n) {
                if (at + n > data.size())
                    return false;
                std::memcpy(dst, data.data() + at, n);
                at += n;
                return true;
            };
            uint32_t count = 0;
            if (!take(&count, 4)) {
                error = label + " is truncated";
                return false;
            }
            out.clear();
            out.reserve(count);
            for (uint32_t i = 0; i < count; i++) {
                uint16_t nameLen = 0;
                uint32_t nbtLen = 0;
                NamedNbt entry;
                if (!take(&nameLen, 2)) {
                    error = label + " is truncated";
                    return false;
                }
                entry.name.resize(nameLen);
                if (!take(entry.name.data(), nameLen) || !take(&nbtLen, 4)) {
                    error = label + " is truncated";
                    return false;
                }
                entry.nbt.resize(nbtLen);
                if (!take(entry.nbt.data(), nbtLen)) {
                    error = label + " is truncated";
                    return false;
                }
                out.push_back(std::move(entry));
            }
            return true;
        }

        bool ReadBlobs(const fs::path& path, std::vector<NamedNbt>& out, std::string& error) {
            std::vector<uint8_t> data;
            if (!file::ReadBytes(path, data)) {
                error = "cannot read " + path.string();
                return false;
            }
            return ParseBlobs(data, path.string(), out, error);
        }
    }

    BedrockData& BedrockData::Instance() {
        static BedrockData data;
        return data;
    }

    fs::path BedrockData::Find(const std::string& hint) {
        std::error_code ec;
        const char* env = std::getenv("PERLITE_BEDROCK_DATA");
        for (const std::string& base : {hint, env ? std::string(env) : std::string(), std::string("data"),
                                        std::string(PERLITE_BEDROCK_DIR), std::string("../data")}) {
            if (base.empty())
                continue;
            for (const char* sub : {"", "bedrock", "data/bedrock"}) {
                const fs::path dir = fs::path(base) / sub;
                if (fs::is_regular_file(dir / "items.json", ec))
                    return dir;
            }
        }
        return {};
    }

    bool BedrockData::ParseItems(const std::string& text, const std::string& label, std::string& error) {
        const auto document = json::Document::Parse(text);
        const json::View root = json::Root(document);
        if (!document || !root.isArray()) {
            error = label + " is not a JSON array";
            return false;
        }
        items.clear();
        for (json::View e : root.items()) {
            VanillaItem item;
            item.name = e[0].str();
            item.networkId = static_cast<int16_t>(e[1].int64());
            item.version = static_cast<int32_t>(e[2].int64());
            item.componentBased = e[3].int64() != 0;
            item.maxStack = static_cast<int>(std::clamp<int64_t>(e[4].int64(0), 0, 255));
            item.maxDurability = static_cast<int>(std::clamp<int64_t>(e[5].int64(-1), -1, 65535));
            if (!item.name.empty())
                items.push_back(std::move(item));
        }
        if (items.empty()) {
            error = label + " lists no items";
            return false;
        }
        return true;
    }

    bool BedrockData::Load(const fs::path& dir, std::string& error) {
        loaded = false;
        std::string text;
        if (!file::Read(dir / "items.json", text)) {
            error = "cannot read " + (dir / "items.json").string();
            return false;
        }
        if (!ParseItems(text, (dir / "items.json").string(), error) ||
            !ReadBlobs(dir / "item_components.bin", itemComponents, error) ||
            !ReadBlobs(dir / "block_properties.bin", blockProperties, error))
            return false;
        if (std::ranges::any_of(items, [](const VanillaItem& item) {
                return item.maxStack == 0;
            })) {
            using namespace bedrock_embedded;
            const std::string builtinText(reinterpret_cast<const char*>(items_json), items_json_size);
            BedrockData builtin;
            if (!builtin.ParseItems(builtinText, "the built-in items.json", error))
                return false;

            std::unordered_map<std::string_view, int> stackSizes;
            stackSizes.reserve(builtin.Items().size());
            for (const VanillaItem& item : builtin.Items())
                stackSizes.emplace(item.name, item.maxStack);
            for (VanillaItem& item : items) {
                if (item.maxStack != 0)
                    continue;
                if (const auto cap = stackSizes.find(item.name); cap != stackSizes.end())
                    item.maxStack = cap->second;
            }
        }
        loaded = true;
        return true;
    }

    bool BedrockData::LoadBuiltin(std::string& error) {
        using namespace bedrock_embedded;
        loaded = false;
        const std::string text(reinterpret_cast<const char*>(items_json), items_json_size);
        if (!ParseItems(text, "the built-in items.json", error) ||
            !ParseBlobs({item_components_bin, item_components_bin_size}, "the built-in item_components.bin",
                        itemComponents, error) ||
            !ParseBlobs({block_properties_bin, block_properties_bin_size},
                        "the built-in block_properties.bin", blockProperties, error))
            return false;
        loaded = true;
        return true;
    }
}
