#include "embed/HostConfig.hpp"

#include "server/ViewDistance.hpp"
#include "util/Json.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <optional>

namespace perlin::server {
    std::expected<ServerConfig, std::string> HostConfig(const std::string& dir, const std::string& overrides,
                                                        bool loopbackOnly) {
        std::string error;
        ServerConfig config = ServerConfig::LoadDirectory(dir, &error);
        if (!error.empty())
            LogWarn("perlite", "{}", error);
        config.dataDir = dir;
        if (config.pluginDir.empty())
            config.pluginDir = dir + "/plugins";
        config.loopbackOnly = loopbackOnly;
        config.viewDistance =
            EmbeddedViewDistanceLimit(config.viewDistance, config.loopbackOnly, std::nullopt, std::nullopt);
        if (!overrides.empty()) {
            const auto document = json::Document::Parse(overrides, false, &error);
            const json::View over = json::Root(document);
            if (document) {
                if (over["name"].isString())
                    config.name = over["name"].str();
                if (over["port"].int64(0) > 0)
                    config.port = static_cast<uint16_t>(over["port"].int64());
                const auto distance = [&](const char* key) -> std::optional<int64_t> {
                    const auto& value = over[key];
                    return value.isNumber() ? std::optional<int64_t>(value.int64()) : std::nullopt;
                };
                config.viewDistance =
                    EmbeddedViewDistanceLimit(config.viewDistance, config.loopbackOnly,
                                              distance("view_distance"), distance("max_view_distance"));
                if (over["max_players"].int64(0) > 0)
                    config.maxPlayers = static_cast<uint32_t>(over["max_players"].int64());
                if (const int64_t gm = over["gamemode"].int64(-1); gm == 0 || gm == 1 || gm == 2 || gm == 6)
                    config.gameMode = static_cast<int>(gm);
                // Never accept host plugin paths from a public network server.
                if (config.loopbackOnly && over["host_plugins"].isArray()) {
                    config.hostPluginsProvided = true;
                    for (const auto& item : over["host_plugins"].items()) {
                        if (!item["id"].isString() || !item["path"].isString() ||
                            !item["manifest"].isString())
                            continue;
                        const auto permissions = item["permissions"].int64(-1);
                        if (permissions < 0 || permissions > 0xffffffffLL)
                            continue;
                        config.hostPlugins.push_back({item["id"].str(), item["path"].str(),
                                                      item["manifest"].str(),
                                                      static_cast<uint32_t>(permissions)});
                    }
                }
                if (over["plugin_dir"].isString())
                    config.pluginDir = over["plugin_dir"].str();
                if (over["generator"].isString())
                    config.generator = over["generator"].str();
                if (over["block_data_dir"].isString())
                    config.blockDataDir = over["block_data_dir"].str();
                if (over["max_threads"].int64(0) > 0)
                    config.maxThreads = static_cast<decltype(config.maxThreads)>(
                        std::clamp<int64_t>(over["max_threads"].int64(), 1, 256));
                if (over["world_storage"].isString())
                    config.worldStorage = over["world_storage"].str();
                if (over["level_name"].isString())
                    config.levelName = over["level_name"].str();
                // New-world settings from a host's world creation screen; an existing world keeps its own
                if (over["world_folder"].isString())
                    config.worldFolder = over["world_folder"].str();
                if (const int64_t d = over["difficulty"].int64(-1); d >= 0 && d <= 3)
                    config.difficulty = static_cast<int>(d);
                if (over["allow_cheats"].isBool())
                    config.allowCheats = over["allow_cheats"].boolean();
                if (over["bonus_chest"].isBool())
                    config.bonusChest = over["bonus_chest"].boolean();
                if (over["flat_layers"].isString())
                    config.SetProperty("perlite-flat-layers", over["flat_layers"].str());
                if (over["hardcore"].isBool())
                    config.hardcore = over["hardcore"].boolean();
                if (config.hardcore)
                    config.difficulty = 3;
                if (over["generate_structures"].isBool())
                    config.generateStructures = over["generate_structures"].boolean();
                if (over["seed_text"].isString() && !over["seed_text"].str().empty()) {
                    config.levelSeedText = over["seed_text"].str();
                    config.seed = ServerConfig::SeedFromText(config.levelSeedText);
                    config.randomSeed = false;
                }
                if (over["autosave_seconds"].isNumber())
                    config.autosaveSeconds = static_cast<uint32_t>(
                        std::clamp<int64_t>(over["autosave_seconds"].int64(), 0, 86400));
                if (over["seed"].isNumber()) {
                    config.seed = static_cast<uint64_t>(over["seed"].int64());
                    config.randomSeed = false;
                }
            } else {
                return std::unexpected("config_json: " + error);
            }
        }
        if (loopbackOnly)
            config.compressionThreshold = 65535; // the reader is in this process
        // The only public transport is NetherNet; loopback is private to the embedding host.
        config.nethernet = !config.loopbackOnly;
        return config;
    }
}
