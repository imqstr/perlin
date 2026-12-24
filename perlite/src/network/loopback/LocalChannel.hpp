#pragma once
#include "network/Connection.hpp"

namespace perlin::server {
    // Whole packets between the server thread and the client thread that owns the session.
    class LocalChannel final : public Connection, public std::enable_shared_from_this<LocalChannel> {
    public:
        // Enough chunks for the client to stay busy for a frame, few enough to keep other packets prompt.
        static constexpr size_t kChunkWindow = 64;

        explicit LocalChannel(EventQueue& server) : server(server) {}

        bool Send(const uint8_t*, size_t, bool) override {
            return false;
        }
        bool CarriesPackets() const override {
            return true;
        }
        bool SendPackets(std::vector<Packet>& packets) override;
        bool TakesChunks() override;
        void Close() override;
        bool Alive() const override {
            std::lock_guard lock(mutex);
            return open;
        }
        std::string Describe() const override {
            return "local client";
        }
        bool Local() const override {
            return true;
        }

        bool SendToServer(Packet packet);
        bool Receive(Packet& out);
        bool WaitForPacket(std::chrono::milliseconds limit);
        void SetChunkBacklog(size_t chunks);
        void Leave();

    private:
        EventQueue& server;
        mutable std::mutex mutex;
        bool open = true;
        std::condition_variable arrived;
        std::vector<Packet> inbox;
        size_t backlog = 0;
        bool serverWaits = false;
        // Only the client's thread uses these.
        std::vector<Packet> reading;
        size_t nextRead = 0;
    };
}
