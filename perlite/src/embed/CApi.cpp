#include "perlite/perlite.h"

#include "embed/HostConfig.hpp"
#include "util/Log.hpp"
#include "util/ThreadName.hpp"
#include "network/session/SessionInternal.hpp"
#include "server/Server.hpp"

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

using namespace perlin::server;
using perlin::LogError;
using perlin::NameThisThread;

struct perlite_server {
    std::unique_ptr<Server> server;
    std::thread thread;
    std::atomic<bool> asyncRunning{false};

    std::atomic<bool> finished{false};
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
        auto config = HostConfig(options && options->data_dir ? options->data_dir : ".",
                                 options && options->config_json ? options->config_json : "",
                                 options && options->loopback_only);
        if (!config) {
            g_error = config.error();
            return nullptr;
        }
        auto* s = new perlite_server();
        s->server = std::make_unique<Server>(std::move(*config));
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
        } catch (...) {
            LogError("perlite", "Server crashed");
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
