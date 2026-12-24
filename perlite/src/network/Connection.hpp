#pragma once
#include "network/Transport.hpp"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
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
        uint64_t id = 0;
        std::string offerSdp;
    };

    struct NetEvent {
        enum class Type : uint8_t { Open, Message, Close, HostPause, HostResume };
        Type type = Type::Message;
        std::shared_ptr<Connection> connection;
        std::vector<uint8_t> data;
    };

    class EventQueue {
    public:
        void Push(NetEvent event) {
            std::lock_guard lock(mutex);
            events.push_back(std::move(event));
        }
        void Drain(std::vector<NetEvent>& out) {
            std::lock_guard lock(mutex);
            while (!events.empty()) {
                out.push_back(std::move(events.front()));
                events.pop_front();
            }
        }

    private:
        std::mutex mutex;
        std::deque<NetEvent> events;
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
