#include <algorithm>
#include "perlite/perlite.h"

#include "util/Json.hpp"
#include "util/Log.hpp"
#include "util/ThreadName.hpp"
#include "network/session/SessionInternal.hpp"
#include "server/Server.hpp"
#include "server/ViewDistance.hpp"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

using namespace perlin::server;
using perlin::LogError;
using perlin::LogWarn;
using perlin::NameThisThread;

struct perlite_server {
    std::unique_ptr<Server> server;
    std::thread thread;
    std::atomic<bool> asyncRunning{false};

    std::atomic<bool> finished{false};
    std::atomic<bool> crashed{false};
};

struct perlite_conn {
    std::shared_ptr<LoopbackListener::Endpoint> endpoint;

    std::vector<uint8_t> held;
    bool hasHeld = false;
};

namespace {
    thread_local std::string g_error;
    perlite_log_fn g_log = nullptr;
    void* g_logUser = nullptr;

    void HostLine(perlin::LogLevel level, std::string_view, std::string_view text) {
        g_log(static_cast<int>(level) + 1, std::string(text).c_str(), g_logUser);
    }
}

extern "C" {

PERLITE_API uint32_t perlite_abi_version(void) {
    return 1;
}

PERLITE_API int32_t perlite_bedrock_protocol(void) {
    return perlin::kBedrockProtocol;
}

PERLITE_API const char* perlite_bedrock_version(void) {
    return perlin::kBedrockVersion;
}

PERLITE_API void perlite_set_log(perlite_log_fn fn, void* user) {
    g_log = fn;
    g_logUser = user;
    perlin::logSink = fn ? HostLine : perlin::WriteLogLine;
}

PERLITE_API const char* perlite_last_error(void) {
    return g_error.c_str();
}

PERLITE_API perlite_server* perlite_create(const perlite_options* options) {
    try {
        ServerConfig config;
        std::string dir = options && options->data_dir ? options->data_dir : ".";
        std::string error;
        config = ServerConfig::LoadDirectory(dir, &error);
        if (!error.empty())
            LogWarn("perlite", "{}", error);
        config.dataDir = dir;
        config.workers = options ? static_cast<perlin::ThreadPool*>(options->workers) : nullptr;
        if (config.pluginDir.empty())
            config.pluginDir = dir + "/plugins";
        config.loopbackOnly = options && options->loopback_only;
        config.viewDistance =
            EmbeddedViewDistanceLimit(config.viewDistance, config.loopbackOnly, std::nullopt, std::nullopt);
        if (options && options->config_json) {

            const auto document = perlin::json::Document::Parse(options->config_json, false, &error);
            const perlin::json::View over = perlin::json::Root(document);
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
                g_error = "config_json: " + error;
                return nullptr;
            }
        }
        if (options && options->loopback_only) {
            config.loopbackOnly = true;
            // In-process only: compressing a batch that the same process inflates again gains nothing. The
            // NetworkSettings threshold (the protocol's own switch) keeps batches below 65535 bytes as they are.
            config.compressionThreshold = 65535;
        }
        // The only public transport is NetherNet; loopback is private to the embedding host.
        config.nethernet = !config.loopbackOnly;
        auto* s = new perlite_server();
        s->server = std::make_unique<Server>(std::move(config));
        return s;
    } catch (const std::exception& e) {
        g_error = e.what();
        return nullptr;
    }
}

PERLITE_API int perlite_start(perlite_server* s) {
    if (!s)
        return -1;
    std::string error;
    if (!s->server->Start(error)) {
        g_error = error;
        return -1;
    }
    return 0;
}

PERLITE_API int perlite_run_async(perlite_server* s) {
    if (!s || s->asyncRunning.exchange(true))
        return -1;
    s->thread = std::thread([s] {
        NameThisThread("Server thread");
        try {
            s->server->Run();
        } catch (const std::exception& e) {

            LogError("perlite", "server crashed: {}", e.what());
            s->crashed = true;
        } catch (...) {
            LogError("perlite", "Server crashed");
            s->crashed = true;
        }
        s->finished = true;
    });
    return 0;
}

PERLITE_API int perlite_is_running(perlite_server* s) {
    return s && s->asyncRunning && !s->finished ? 1 : 0;
}

PERLITE_API int perlite_set_paused(perlite_server* s, int paused) {
    return s && s->server->SetEmbeddedPaused(paused != 0) ? 0 : -1;
}

PERLITE_API void perlite_tick(perlite_server* s) {
    if (s)
        s->server->Tick();
}

PERLITE_API void perlite_stop(perlite_server* s) {
    if (!s)
        return;
    s->server->RequestStop();
    s->server->Wake();
    if (s->thread.joinable())
        s->thread.join();
    s->asyncRunning = false;
    s->server->Stop();
}

PERLITE_API void perlite_destroy(perlite_server* s) {
    if (!s)
        return;
    perlite_stop(s);
    delete s;
}

PERLITE_API void perlite_command(perlite_server* s, const char* line) {
    if (s && line)
        s->server->RunConsoleCommand(line);
}

PERLITE_API perlite_conn* perlite_connect_loopback(perlite_server* s) {
    if (!s)
        return nullptr;
    auto endpoint = s->server->Loopback().Connect();
    if (!endpoint)
        return nullptr;
    auto* c = new perlite_conn();
    c->endpoint = std::move(endpoint);
    return c;
}

PERLITE_API int perlite_conn_send(perlite_conn* c, const uint8_t* data, size_t size) {
    return c && c->endpoint->Send(data, size) ? 1 : 0;
}

PERLITE_API int perlite_conn_receive(perlite_conn* c, uint8_t* buf, size_t capacity, size_t* size) {
    if (!c)
        return 0;
    if (!c->hasHeld) {
        if (!c->endpoint->Receive(c->held))
            return 0;
        c->hasHeld = true;
    }
    if (size)
        *size = c->held.size();
    if (c->held.size() > capacity)
        return -1;
    std::copy(c->held.begin(), c->held.end(), buf);
    c->hasHeld = false;
    return 1;
}

PERLITE_API int perlite_conn_alive(perlite_conn* c) {
    return c && c->endpoint->Alive() ? 1 : 0;
}

PERLITE_API void perlite_conn_close(perlite_conn* c) {
    if (!c)
        return;
    c->endpoint->Close();
    delete c;
}
}
