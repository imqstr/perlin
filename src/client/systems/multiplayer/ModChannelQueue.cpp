#include "client/systems/multiplayer/ModChannelQueue.hpp"

namespace perlin {
    bool ModChannelQueue::Push(std::string_view id, std::string_view data) {
        if (!id.starts_with("perlin:") || id.size() <= 7 || id.size() > 71 || data.size() > MaxPayload)
            return false;

        const size_t cost = id.size() + data.size() + sizeof(Message);
        if (messages.size() >= MaxMessages || cost > MaxBytes - bytes)
            return false;
        messages.push_back({std::string(id), std::string(data)});
        bytes += cost;
        return true;
    }

    std::vector<ModChannelQueue::Message> ModChannelQueue::Take() {
        std::vector<Message> batch;
        batch.swap(messages);
        bytes = 0;
        return batch;
    }

    void ModChannelQueue::Clear() {
        messages.clear();
        bytes = 0;
    }

    size_t ModChannelQueue::Bytes() const {
        return bytes;
    }
}
