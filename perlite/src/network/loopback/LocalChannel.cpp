#include "network/loopback/LocalChannel.hpp"

#include <iterator>

namespace perlin::server {
    bool LocalChannel::SendPackets(std::vector<Packet>& packets) {
        const auto now = NetworkClock::now();
        for (Packet& packet : packets) {
            packet.received = now;
        }
        {
            std::lock_guard lock(mutex);
            if (!open) {
                return false;
            }
            if (inbox.empty()) {
                inbox.swap(packets);
            } else {
                inbox.insert(inbox.end(), std::make_move_iterator(packets.begin()),
                             std::make_move_iterator(packets.end()));
            }
        }
        packets.clear();
        arrived.notify_one();
        return true;
    }

    bool LocalChannel::TakesChunks() {
        std::lock_guard lock(mutex);
        serverWaits = inbox.size() + backlog >= kChunkWindow;
        return !serverWaits;
    }

    void LocalChannel::Close() {
        {
            std::lock_guard lock(mutex);
            open = false;
        }
        arrived.notify_one();
    }

    bool LocalChannel::SendToServer(Packet packet) {
        if (!Alive()) {
            return false;
        }
        server.Push({.type = NetEvent::Type::Packet,
                     .connection = shared_from_this(),
                     .data = std::move(packet.body),
                     .packet = packet.id});
        return true;
    }

    bool LocalChannel::Receive(Packet& out) {
        if (nextRead == reading.size()) {
            reading.clear();
            nextRead = 0;
            std::lock_guard lock(mutex);
            reading.swap(inbox);
        }
        if (reading.empty()) {
            return false;
        }
        out = std::move(reading[nextRead++]);
        return true;
    }

    bool LocalChannel::WaitForPacket(std::chrono::milliseconds limit) {
        if (nextRead < reading.size()) {
            return true;
        }
        std::unique_lock lock(mutex);
        return arrived.wait_for(lock, limit, [this] {
            return !inbox.empty() || !open;
        });
    }

    void LocalChannel::SetChunkBacklog(size_t chunks) {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            backlog = chunks + reading.size() - nextRead;
            if (serverWaits && inbox.size() + backlog < kChunkWindow / 2) {
                serverWaits = false;
                wake = true;
            }
        }
        if (wake) {
            server.Wake();
        }
    }

    void LocalChannel::Leave() {
        {
            std::lock_guard lock(mutex);
            if (!std::exchange(open, false)) {
                return;
            }
        }
        server.Push({.type = NetEvent::Type::Close, .connection = shared_from_this()});
    }
}
