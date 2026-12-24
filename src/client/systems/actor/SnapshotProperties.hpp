#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::entity {
    // Snapshot destinations are reused across frames. A mutation gets an
    // identity shared by copies of that revision only. Entity removal and
    // unordered_map reordering cannot associate old data with a new actor.
    // Expose read-only iterators so writes cannot bypass revision tracking.
    template <class T> class SnapshotProperties {
        // Usually zero to a handful of keys. Contiguous entries also let
        // vector assignment reuse existing strings when every value changes.
        using Entry = std::pair<std::string, T>;
        std::vector<Entry> data;
        static auto Lower(auto& values, std::string_view key) {
            return std::ranges::lower_bound(values, key, {}, &Entry::first);
        }
        inline static std::atomic<uint64_t> nextRevision{1};
        uint64_t revision = 0;

    public:
        SnapshotProperties() = default;
        SnapshotProperties(const SnapshotProperties&) = default;
        SnapshotProperties(SnapshotProperties&& other) noexcept
            : data(std::move(other.data)), revision(std::exchange(other.revision, 0)) {}
        SnapshotProperties& operator=(SnapshotProperties&& other) noexcept {
            if (this != &other) {
                data = std::move(other.data);
                revision = std::exchange(other.revision, 0);
            }
            return *this;
        }
        SnapshotProperties& operator=(const SnapshotProperties& other) {
            if (this != &other &&
                (revision != other.revision || (!revision && (!data.empty() || !other.data.empty())))) {
                data = other.data;
                revision = other.revision;
            }
            return *this;
        }
        void Set(const std::string& key, const T& value) {
            auto it = Lower(data, key);
            if (it != data.end() && it->first == key)
                it->second = value;
            else
                data.emplace(it, key, value);
            revision = nextRevision.fetch_add(1, std::memory_order_relaxed);
        }
        void assignSorted(const std::map<std::string, T>& values) {
            data.assign(values.begin(), values.end());
            revision = data.empty() ? 0 : nextRevision.fetch_add(1, std::memory_order_relaxed);
        }
        [[nodiscard]] bool empty() const noexcept {
            return data.empty();
        }
        auto begin() const {
            return data.begin();
        }
        auto end() const {
            return data.end();
        }
        auto find(std::string_view key) const {
            const auto it = Lower(data, key);
            return it != data.end() && it->first == key ? it : data.end();
        }
        bool contains(std::string_view key) const {
            return find(key) != data.end();
        }
        size_t size() const {
            return data.size();
        }
        const T& at(std::string_view key) const {
            const auto it = find(key);
            if (it == data.end())
                throw std::out_of_range("entity property");
            return it->second;
        }
    };

}
