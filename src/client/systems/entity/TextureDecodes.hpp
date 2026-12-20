#pragma once

#include "client/systems/resources/TextureLoader.hpp"
#include "util/ThreadPool.hpp"
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace perlin::entity {
    struct DecodedTexture {
        Texture body, eyes;
        bool found = false;

        // The body uses binary alpha. Only allocate the second image when
        // a partially transparent pixel actually contributes to the glow.
        void SplitEmissive() {
            for (size_t i = 3; i < body.pixels.size(); i += 4) {
                auto& alpha = body.pixels[i];
                if (alpha == 0 || alpha == 255) {
                    if (!eyes.pixels.empty())
                        eyes.pixels[i] = 0;
                    continue;
                }
                if (eyes.pixels.empty()) {
                    eyes = body;
                    for (size_t j = 3; j < i; j += 4)
                        eyes.pixels[j] = 0;
                }
                alpha = 255;
                eyes.pixels[i] = 255;
            }
        }
    };

    // The render thread owns the results. Workers only own their input and task state.
    // A pack change discards futures without joining running IO or accepting stale results.
    class TextureDecodes {
    public:
        void Start() {
            if (!pool) {
                const size_t workers = HardwareThreads() <= 4 ? 1 : 2;
                pool = std::make_unique<ThreadPool>(workers, true, "entity-images", false, kMaxPending);
            }
        }
        void BeginFrame() {
            ++frame;
            // Actors that left the scene no longer poll. Reclaim their results
            // once per frame so a full queue never scans per rejected layer.
            std::erase_if(pending, [&](const auto& pair) {
                return frame - pair.second.lastSeen > 1 && Ready(pair.second.result);
            });
        }

        template <class Decode> bool Poll(const std::string& key, Decode&& decode, DecodedTexture& out) {
            auto job = pending.find(key);
            if (job == pending.end()) {
                if (pending.size() >= kMaxPending)
                    return false;
                Start();
                if (!generation)
                    generation = std::make_shared<int>(0);
                auto task =
                    std::make_shared<std::packaged_task<DecodedTexture()>>(std::forward<Decode>(decode));
                auto result = task->get_future();
                std::weak_ptr<int> current = generation;
                if (pool->TrySubmitImmediate([current, task] {
                        if (!current.expired())
                            (*task)();
                    }))
                    pending.emplace(key, Entry{std::move(result), frame});
                return false;
            }
            job->second.lastSeen = frame;
            if (!Ready(job->second.result))
                return false;
            auto result = std::move(job->second.result);
            pending.erase(job);
            out = result.get();
            return true;
        }

        void Clear() {
            generation.reset();
            pending.clear();
        }
        void Shutdown() {
            Clear();
            pool.reset();
        }

    private:
        static constexpr size_t kMaxPending = 64;
        using Result = std::future<DecodedTexture>;
        std::unique_ptr<ThreadPool> pool;
        std::shared_ptr<int> generation;
        struct Entry {
            Result result;
            uint64_t lastSeen;
        };
        uint64_t frame = 0;
        std::unordered_map<std::string, Entry> pending;

        static bool Ready(const Result& f) {
            return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        }
    };
}
