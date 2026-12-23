#pragma once
#include "network/Transport.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace perlin::server {
    struct ServerConfig;

    class Connection {
    public:
        virtual ~Connection() = default;
        virtual bool Send(const uint8_t* data, size_t size, bool reliable) = 0;
        virtual void Close() = 0;
        virtual bool Alive() const = 0;
        virtual std::string Describe() const = 0;
        virtual bool Local() const {
            return false;
        }
        virtual std::string RemoteIp() const {
            return {};
        }
        virtual bool SecureTransport() const {
            return false;
        }
        // A client in the same process takes whole packets, without batches.
        virtual bool CarriesPackets() const {
            return false;
        }
        virtual bool SendPackets(std::vector<Packet>&) {
            return false;
        }
        // Whether such a client keeps up with the chunks it was sent. The server is woken once it does.
        virtual bool TakesChunks() {
            return true;
        }
        uint64_t id = 0;
        std::string offerSdp;
    };

    struct NetEvent {
        enum class Type : uint8_t { Open, Message, Packet, Close, HostPause, HostResume };
        Type type = Type::Message;
        std::shared_ptr<Connection> connection;
        std::vector<uint8_t> data;
        uint32_t packet = 0;
    };

    class EventQueue {
    public:
        void Push(NetEvent event) {
            {
                std::lock_guard lock(mutex);
                events.push_back(std::move(event));
            }
            ready.notify_one();
        }
        void Drain(std::vector<NetEvent>& out) {
            out.clear();
            std::lock_guard lock(mutex);
            out.swap(events);
        }
        // Ends a wait without an event.
        void Wake() {
            {
                std::lock_guard lock(mutex);
                woken = true;
            }
            ready.notify_one();
        }
        // True when there is something to do before the deadline.
        bool WaitUntil(std::chrono::steady_clock::time_point deadline) {
            std::unique_lock lock(mutex);
            const bool called = ready.wait_until(lock, deadline, [this] {
                return woken || !events.empty();
            });
            woken = false;
            return called;
        }

    private:
        std::mutex mutex;
        std::condition_variable ready;
        std::vector<NetEvent> events;
        bool woken = false;
    };

    class Listener {
    public:
        virtual ~Listener() = default;
        virtual const char* Name() const = 0;
        virtual bool Start(EventQueue& queue, std::string& error) = 0;
        virtual void Stop() = 0;
    };

    // What the server answers to a search on the network. Called from the listener's threads.
    using ServerStatus = std::function<NetherNetServerInfo()>;
    // Null in a build without NetherNet.
    std::unique_ptr<Listener> CreateNetherNetListener(const ServerConfig& config, ServerStatus status);
}
