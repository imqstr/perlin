#include "client/systems/resources/PlayerHeadTextures.hpp"
#include "network/http/Http.hpp"
#include "network/java/JavaTextures.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace perlin::playerheads {
    bool Normalize(Texture& texture) {
        if (texture.width != 64 || (texture.height != 32 && texture.height != 64) ||
            texture.pixels.size() != static_cast<size_t>(64 * texture.height * 4))
            return false;
        if (texture.height == 32) {
            bool opaqueHat = true;
            for (int y = 0; y < 16; ++y)
                for (int x = 32; x < 64; ++x)
                    opaqueHat &= texture.pixels[(y * 64 + x) * 4 + 3] >= 128;
            if (opaqueHat)
                for (int y = 0; y < 16; ++y)
                    for (int x = 32; x < 64; ++x)
                        texture.pixels[(y * 64 + x) * 4 + 3] = 0;
            texture.pixels.resize(64 * 64 * 4, 0);
            texture.height = 64;
        }
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 32; ++x)
                texture.pixels[(y * 64 + x) * 4 + 3] = 255;
        return true;
    }

    namespace {
        constexpr size_t kMaxEntries = 512;
        constexpr size_t kMaxJobs = 2;
        using Clock = std::chrono::steady_clock;
        struct Entry {
            Texture texture;
            Clock::time_point touched = Clock::now();
            Clock::time_point retryAfter{};
            bool pending = false;
        };
        struct Job {
            std::string path;
            std::future<Texture> result;
        };
        Texture Download(const std::string& path) {
            Texture texture;
            const auto response = http::Request("textures.minecraft.net", 443, true, "GET", path, {}, {}, {}, 8);
            if (response.status != 200 || !java::ValidTexturePng(response.body, false) ||
                !LoadTextureMemory(reinterpret_cast<const unsigned char*>(response.body.data()),
                                   response.body.size(), texture) || !Normalize(texture))
                return {};
            return texture;
        }
        struct Cache {
            std::mutex mutex;
            std::unordered_map<std::string, Entry> entries;
            std::vector<Job> jobs;
            uint64_t revision = 0;

            void Poll() {
                for (auto it = jobs.begin(); it != jobs.end();) {
                    if (it->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                        ++it;
                        continue;
                    }
                    auto& entry = entries.at(it->path);
                    try {
                        entry.texture = it->result.get();
                    } catch (...) {
                        entry.texture = {};
                    }
                    entry.pending = false;
                    if (entry.texture.width)
                        ++revision;
                    else
                        entry.retryAfter = Clock::now() + std::chrono::minutes(1);
                    it = jobs.erase(it);
                }
                // Start the most recently requested work first. Unseen entries are evicted
                // below, so large inventories cannot create unbounded threads or requests.
                while (jobs.size() < kMaxJobs) {
                    auto next = entries.end();
                    const auto now = Clock::now();
                    for (auto it = entries.begin(); it != entries.end(); ++it)
                        if (!it->second.pending && !it->second.texture.width && it->second.retryAfter <= now &&
                            now - it->second.touched < std::chrono::minutes(2) &&
                            (next == entries.end() || it->second.touched > next->second.touched))
                            next = it;
                    if (next == entries.end())
                        break;
                    try {
                        auto result = std::async(std::launch::async, Download, next->first);
                        jobs.push_back({next->first, std::move(result)});
                        next->second.pending = true;
                    } catch (...) {
                        next->second.retryAfter = now + std::chrono::minutes(1);
                        break;
                    }
                }
            }

            Entry* Find(const std::string& path) {
                if (path.empty() || java::TexturePath("https://textures.minecraft.net" + path) != path)
                    return nullptr;
                auto it = entries.find(path);
                if (it == entries.end()) {
                    if (entries.size() >= kMaxEntries) {
                        auto oldest = entries.end();
                        for (auto candidate = entries.begin(); candidate != entries.end(); ++candidate)
                            if (!candidate->second.pending &&
                                (oldest == entries.end() || candidate->second.touched < oldest->second.touched))
                                oldest = candidate;
                        if (oldest == entries.end())
                            return nullptr;
                        entries.erase(oldest);
                    }
                    it = entries.try_emplace(path).first;
                }
                it->second.touched = Clock::now();
                Poll();
                return &it->second;
            }
        };
        Cache& Shared() {
            static Cache cache;
            return cache;
        }
    }

    bool Get(const std::string& path, Texture& out) {
        auto& cache = Shared();
        std::lock_guard lock(cache.mutex);
        auto* entry = cache.Find(path);
        if (!entry || !entry->texture.width)
            return false;
        out = entry->texture;
        return true;
    }
    bool Available(const std::string& path) {
        auto& cache = Shared();
        std::lock_guard lock(cache.mutex);
        auto* entry = cache.Find(path);
        return entry && entry->texture.width > 0;
    }
    uint64_t Revision() {
        auto& cache = Shared();
        std::lock_guard lock(cache.mutex);
        cache.Poll();
        return cache.revision;
    }
}
