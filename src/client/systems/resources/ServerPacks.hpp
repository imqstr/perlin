#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace perlin {
    class ServerPacks {
    public:
        static ServerPacks& Instance();
        void SetRoot(const std::string& directory);
        void Clear();
        bool Mount(const std::string& zipPath, const std::string& id, const std::string& contentKey);
        struct PackRef {
            std::string zipPath, id, contentKey;
        };
        void Replace(const std::vector<PackRef>& packs);
        std::vector<std::string> Directories() const;
        // The folders of the player's own packs, below those of the server.
        void SetLocal(std::vector<std::string> folders);
        // Both, the lowest first. For what images are not: entities, models, animations, particles, fogs.
        std::vector<std::string> Overlays() const;
        uint32_t OverlayGeneration() const {
            return generation + localGeneration;
        }

        struct LookupRoot {
            std::string path;
            bool extracted;
        };
        struct LookupSnapshot {
            uint32_t version = 0;
            std::vector<LookupRoot> roots;
        };

        // A caller-owned snapshot avoids copying all paths and locking once per extension.
        // Classify pinned folders by name even when they are interleaved with mounted packs.
        void RefreshLookup(LookupSnapshot& snapshot) const {
            if (snapshot.version == Generation())
                return;
            std::lock_guard lock(mutex);
            snapshot.roots.clear();
            snapshot.roots.reserve(dirs.size());
            for (const auto& dir : dirs)
                snapshot.roots.push_back({dir, std::find(pinned.begin(), pinned.end(), dir) == pinned.end()});
            snapshot.version = generation.load();
        }

        bool HasServerPacks() const {
            std::lock_guard lock(mutex);
            return dirs.size() > pinned.size();
        }

        bool Extracted(const std::string& dir) const {
            std::lock_guard lock(mutex);
            for (const auto& local : pinned)
                if (local == dir)
                    return false;
            for (const auto& mounted : dirs)
                if (mounted == dir)
                    return true;
            return false;
        }

        void AddDirectory(const std::string& directory);
        uint32_t Generation() const {
            return generation;
        }

        bool Mounting() const {
            return batches.load() > 0;
        }
        class Batch {
        public:
            Batch() {
                Instance().batches++;
            }
            ~Batch() {
                Instance().batches--;
            }
            Batch(const Batch&) = delete;
            Batch& operator=(const Batch&) = delete;
        };

    private:
        std::string Extract(const std::string& zipPath, const std::string& id, const std::string& contentKey);
        mutable std::mutex mutex;
        std::string root;
        std::vector<std::string> dirs;
        std::vector<std::string> pinned;
        std::vector<std::string> local;
        std::atomic<uint32_t> generation{0}, localGeneration{0};
        std::atomic<int> batches{0};
    };
}
