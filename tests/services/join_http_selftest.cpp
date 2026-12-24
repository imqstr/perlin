#include "network/http/Session.hpp"
#include <gtest/gtest.h>
#include <httplib.h>
#include <chrono>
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

TEST(JoinHttp, ReusesItsConnection) {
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
    EXPECT_GT(port, 0);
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
    EXPECT_TRUE(get("/v1/join"));
    EXPECT_TRUE(get("/v1/join?id=42"));
    EXPECT_TRUE(post());
    EXPECT_TRUE(connected());
    EXPECT_TRUE(get("/close"));
    EXPECT_TRUE(connected());
    EXPECT_TRUE(connected());
    EXPECT_TRUE(get("/close"));
    EXPECT_TRUE(connected());
    EXPECT_TRUE(post());
    server.stop();
    listener.join();
    const std::vector<std::string> expected{"GET /v1/join ", "GET /v1/join?id=42 ", "POST /v1/join/42 offer",
                                            "GET /close ",   "GET /close ",         "POST /v1/join/42 offer"};
    EXPECT_EQ(requests, expected);
    ASSERT_EQ(ports.size(), expected.size());
    EXPECT_EQ(ports[0], ports[1]);
    EXPECT_EQ(ports[1], ports[2]);
    EXPECT_NE(ports[2], ports[3]);
    EXPECT_NE(ports[3], ports[4]);
    EXPECT_NE(ports[4], ports[5]);
    EXPECT_FALSE(accepted.try_acquire());
}

TEST(TrustedRoots, AreReadOnceForAllClients) {
    namespace tls = httplib::tls;
    void* roots = perlin::http::TrustedRoots();
    if (!roots)
        GTEST_SKIP() << "this machine has no certificates";
    tls::free_ca_store(roots);
    const auto count = [](const auto& client) {
        std::vector<tls::cert_t> certificates;
        const size_t found = tls::get_ca_certs(client.tls_context(), certificates);
        for (const auto certificate : certificates)
            tls::free_cert(certificate);
        return found;
    };
    httplib::SSLClient first("localhost");
    perlin::http::UseSystemCa(first);
    const size_t trusted = count(first);
    {
        httplib::SSLClient second("localhost");
        perlin::http::UseSystemCa(second);
        EXPECT_EQ(SSL_CTX_get_cert_store(static_cast<SSL_CTX*>(second.tls_context())), roots);
        EXPECT_EQ(count(second), trusted);
    }
    EXPECT_EQ(count(first), trusted) << "a client that closes takes nothing from the others";
}
