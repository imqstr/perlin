#include "network/http/Session.hpp"
#include <httplib.h>
#include <chrono>
#include <cstdio>
#include <semaphore>
#include <mutex>
#include <thread>
#include <vector>

namespace {
    // Count accepted connections separately from actual HTTP requests.
    struct CountingQueue final : httplib::TaskQueue {
        explicit CountingQueue(std::counting_semaphore<>& events) : accepted(events) {}
        bool enqueue(std::function<void()> fn) override {
            accepted.release();
            return pool.enqueue(std::move(fn));
        }
        void shutdown() override {
            pool.shutdown();
        }
        std::counting_semaphore<>& accepted;
        httplib::ThreadPool pool{3};
    };
}

int main() {
    std::counting_semaphore<> accepted(0);
    httplib::Server server;
    server.new_task_queue = [&] {
        return new CountingQueue(accepted);
    };
    std::mutex mutex;
    std::vector<int> ports;
    std::vector<std::string> requests;
    const auto handle = [&](const httplib::Request& req, httplib::Response& res) {
        std::lock_guard lock(mutex);
        ports.push_back(req.remote_port);
        requests.push_back(req.method + " " + req.target + " " + req.body);
        if (req.path == "/close")
            res.set_header("Connection", "close");
        res.set_content("ok", "text/plain");
    };
    server.Get("/v1/join", handle);
    server.Get("/close", handle);
    server.Post("/v1/join/42", handle);
    const int port = server.bind_to_any_port("127.0.0.1");
    if (port <= 0)
        return 1;
    std::thread listener([&] {
        server.listen_after_bind();
    });
    server.wait_until_ready();
    perlin::http::Session session;
    const auto get = [&](const char* path) {
        return session.Request("127.0.0.1", port, false, "GET", path, {}, {}, {}, 3).status == 200;
    };
    const auto post = [&] {
        return session
                   .Request("127.0.0.1", port, false, "POST", "/v1/join/42", "offer", "application/sdp", {},
                            3)
                   .status == 200;
    };
    const auto connected = [&] {
        return accepted.try_acquire_for(std::chrono::seconds(3));
    };
    const bool ok = get("/v1/join") && get("/v1/join?id=42") && post() && connected() && get("/close") &&
                    connected() && connected() && get("/close") && connected() && post();
    server.stop();
    listener.join();
    const std::vector<std::string> expected{"GET /v1/join ", "GET /v1/join?id=42 ", "POST /v1/join/42 offer",
                                            "GET /close ",   "GET /close ",         "POST /v1/join/42 offer"};
    if (!ok || requests != expected || ports[0] != ports[1] || ports[1] != ports[2] || ports[2] == ports[3] ||
        ports[3] == ports[4] || ports[4] == ports[5] || accepted.try_acquire()) {
        std::fprintf(stderr, "signaling connection reuse or request order failed (%zu requests)\n",
                     ports.size());
        return 1;
    }
    std::puts("join HTTP: one connection for three requests, server close and single POST passed");
}
