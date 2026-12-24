#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace perlin::server {
    class PlayerList;

    // The searches of /locate. They run on their own threads and answer when they are done.
    class LocateSearch {
    public:
        // Gives the answer; stops early when the flag is set.
        using Job = std::function<std::string(const std::atomic<bool>& cancelled)>;

        ~LocateSearch() {
            Stop();
        }
        bool Running(uint64_t player) const {
            return asking.contains(player);
        }
        void Start(uint64_t player, Job job);
        void SendAnswers(const PlayerList& players);
        void Stop();

    private:
        std::set<uint64_t> asking; // 0 is the console
        std::vector<std::thread> threads;
        std::atomic<bool> cancelled{false};
        std::mutex mutex;
        std::vector<std::pair<uint64_t, std::string>> answers;
    };
}
