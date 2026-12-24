#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace perlin::replay {
    // Main-thread jobs, submitted from plugin workers. Tickets are never reused.
    template <class Request, class Result> class OwnedJobs {
        static constexpr std::size_t kMaxQueued = 64;
        static constexpr std::ptrdiff_t kMaxActivePerOwner = 32;
        static constexpr std::size_t kMaxRetainedEntries = 512;

        enum class Phase { Queued, Running, Done };
        struct Entry {
            std::string owner;
            Phase phase;
            Result result;
        };
        mutable std::mutex mutex;
        std::deque<std::pair<uint64_t, Request>> queue;
        std::map<uint64_t, Entry> entries;
        uint64_t next = 1;

    public:
        enum class CancelResult { Cancelled, NotFound, RunningOrDone };
        uint64_t Submit(const std::string& owner, const Request& request) {
            std::lock_guard lock(mutex);
            if (queue.size() >= kMaxQueued || !next)
                return 0;
            const auto active = std::count_if(entries.begin(), entries.end(), [&](const auto& entry) {
                return entry.second.owner == owner && entry.second.phase != Phase::Done;
            });
            if (active >= kMaxActivePerOwner)
                return 0;
            const auto ticket = next++;
            entries.emplace(ticket, Entry{owner, Phase::Queued, Result{ticket, false, false, {}, {}}});
            try {
                queue.emplace_back(ticket, request);
            } catch (...) {
                entries.erase(ticket);
                throw;
            }
            return ticket;
        }
        std::optional<std::pair<uint64_t, Request>> Take() {
            std::lock_guard lock(mutex);
            if (queue.empty())
                return std::nullopt;
            auto item = std::move(queue.front());
            queue.pop_front();
            entries.at(item.first).phase = Phase::Running;
            return item;
        }
        void Complete(uint64_t ticket, Result result) {
            std::lock_guard lock(mutex);
            auto it = entries.find(ticket);
            if (it == entries.end() || it->second.phase != Phase::Running)
                return;
            it->second.phase = Phase::Done;
            it->second.result = std::move(result);
            Trim();
        }
        std::optional<Result> Get(const std::string& owner, uint64_t ticket) const {
            std::lock_guard lock(mutex);
            auto it = entries.find(ticket);
            if (it == entries.end() || it->second.owner != owner)
                return std::nullopt;
            return it->second.result;
        }
        std::vector<Result> List(const std::string& owner) const {
            std::lock_guard lock(mutex);
            std::vector<Result> out;
            for (const auto& [_, entry] : entries)
                if (entry.owner == owner)
                    out.push_back(entry.result);
            return out;
        }
        CancelResult Cancel(const std::string& owner, uint64_t ticket) {
            std::lock_guard lock(mutex);
            auto it = entries.find(ticket);
            if (it == entries.end() || it->second.owner != owner)
                return CancelResult::NotFound;
            if (it->second.phase != Phase::Queued)
                return CancelResult::RunningOrDone;
            std::erase_if(queue, [&](const auto& queued) {
                return queued.first == ticket;
            });
            it->second.phase = Phase::Done;
            it->second.result = Result{ticket, true, false, "Cancelled before execution", {}};
            Trim();
            return CancelResult::Cancelled;
        }
        void Drop(const std::string& owner) {
            std::lock_guard lock(mutex);
            std::erase_if(queue, [&](const auto& queued) {
                return entries.at(queued.first).owner == owner;
            });
            std::erase_if(entries, [&](const auto& entry) {
                return entry.second.owner == owner;
            });
        }

    private:
        void Trim() {
            while (entries.size() > kMaxRetainedEntries) {
                auto it = std::find_if(entries.begin(), entries.end(), [](const auto& entry) {
                    return entry.second.phase == Phase::Done;
                });
                if (it == entries.end())
                    break;
                entries.erase(it);
            }
        }
    };
}
