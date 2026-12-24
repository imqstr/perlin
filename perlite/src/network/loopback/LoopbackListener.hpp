#pragma once
#include "network/loopback/LocalChannel.hpp"

#include <atomic>
#include <deque>
#include <mutex>

namespace perlin::server {

    class LoopbackListener final : public Listener {
    public:
        class Endpoint;

        const char* Name() const override {
            return "loopback";
        }
        bool Start(EventQueue& queue, std::string& error) override;
        void Stop() override;

        // A connection that speaks the network's batches, for programs behind the C API.
        std::shared_ptr<Endpoint> Connect();
        std::shared_ptr<LocalChannel> ConnectLocal();

        struct Shared {
            std::mutex mutex;
            std::deque<std::vector<uint8_t>> inbox;
            std::atomic<bool> alive{true};
        };

        class Endpoint {
        public:
            ~Endpoint() {
                Close();
            }

            bool Send(const uint8_t* data, size_t size);

            bool Receive(std::vector<uint8_t>& out);
            void Close();
            bool Alive() const {
                return shared->alive.load();
            }

        private:
            friend class LoopbackListener;
            std::shared_ptr<Shared> shared = std::make_shared<Shared>();
            std::shared_ptr<Connection> peer;
            EventQueue* queue = nullptr;
        };

    private:
        void Open(const std::shared_ptr<Connection>& peer);

        std::mutex mutex;
        EventQueue* events = nullptr;
        uint64_t nextId = 1;
        std::vector<std::weak_ptr<Connection>> peers;
    };
}
