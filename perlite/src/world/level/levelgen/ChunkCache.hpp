#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace perlin::server {
    // Results of the chunk grid that neighbouring chunks need again, shared by the generation threads. The
    // oldest ones make room for new ones.
    template <class T> class ChunkCache {
    public:
        explicit ChunkCache(size_t capacity) : perShard(capacity / kShards) {}

        template <class Make> std::shared_ptr<const T> Get(int x, int z, Make&& make) {
            const uint64_t key =
                (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z);
            Shard& shard = shards[(key * 0x9E3779B97F4A7C15ull) >> 60];
            {
                std::lock_guard lock(shard.mutex);
                if (const auto it = shard.values.find(key); it != shard.values.end()) {
                    return it->second;
                }
            }
            auto made = std::make_shared<const T>(make());
            std::lock_guard lock(shard.mutex);
            const auto [it, inserted] = shard.values.emplace(key, std::move(made));
            const std::shared_ptr<const T> result = it->second;
            if (inserted) {
                if (shard.order.size() < perShard) {
                    shard.order.push_back(key);
                } else {
                    shard.values.erase(std::exchange(shard.order[shard.oldest], key));
                    shard.oldest = (shard.oldest + 1) % perShard;
                }
            }
            return result;
        }

    private:
        static constexpr size_t kShards = 16;
        struct Shard {
            std::mutex mutex;
            std::unordered_map<uint64_t, std::shared_ptr<const T>> values;
            std::vector<uint64_t> order;
            size_t oldest = 0;
        };
        size_t perShard;
        std::array<Shard, kShards> shards;
    };
}
