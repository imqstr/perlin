#pragma once
#include "client/ui/draw/Canvas.hpp"
#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace perlin::ui::draw {
    template <class Release> void ReleaseMeshes(std::vector<Batch>& batches, Release release) {
        for (auto& batch : batches) {
            if (batch.mesh)
                release(batch.mesh);
            batch.mesh = 0;
        }
    }

    inline bool SameGeometry(const Batch& a, const Batch& b) {
        // Animation usually changes the first vertex and leaves all indices intact.
        return a.vertices.size() == b.vertices.size() && a.indices.size() == b.indices.size() &&
               (a.vertices.empty() || std::memcmp(a.vertices.data(), b.vertices.data(),
                                                  a.vertices.size() * sizeof(UiVertex)) == 0) &&
               a.indices == b.indices;
    }

    inline uint64_t GeometryHash(const Batch& batch) {
        // Word fingerprint is only a lookup accelerator; equality is always
        // checked byte-for-byte before transferring GPU ownership.
        uint64_t hash = 14695981039346656037ull;
        auto bytes = [&](const void* data, size_t size) {
            const auto* p = static_cast<const unsigned char*>(data);
            while (size >= 8) {
                uint64_t word;
                std::memcpy(&word, p, sizeof(word));
                hash = (hash ^ word) * 1099511628211ull;
                hash ^= hash >> 32;
                p += 8;
                size -= 8;
            }
            while (size--) {
                hash ^= *p++;
                hash *= 1099511628211ull;
            }
        };
        const size_t counts[] = {batch.vertices.size(), batch.indices.size()};
        bytes(counts, sizeof(counts));
        // Sample large buffers instead of reading every vertex twice when a whole
        // panel moves. SameGeometry still checks every candidate before reuse.
        const auto sample = [&](const void* data, size_t size) {
            constexpr size_t span = 64;
            if (size <= 3 * span) {
                bytes(data, size);
                return;
            }
            const auto* start = static_cast<const unsigned char*>(data);
            bytes(start, span);
            bytes(start + (size - span) / 2, span);
            bytes(start + size - span, span);
        };
        sample(batch.vertices.data(), batch.vertices.size() * sizeof(UiVertex));
        sample(batch.indices.data(), batch.indices.size() * sizeof(uint32_t));
        return hash;
    }

    // A mesh owns geometry, not texture/scissor/layer state. First match stable
    // positions cheaply, then match moved batches (e.g. inserted hover artwork).
    // Each old handle is consumed once even if multiple batches share geometry.
    template <class Release, class Update>
    void ReconcileMeshes(std::vector<Batch>& previous, std::vector<Batch>& next, Release release,
                         Update update) {
        for (size_t i = 0; i < std::min(previous.size(), next.size()); ++i) {
            auto& a = previous[i];
            auto& b = next[i];
            if (a.mesh && !b.mesh && SameGeometry(a, b)) {
                b.mesh = a.mesh;
                a.mesh = 0;
            }
        }
        // A lone change at a stable index already failed SameGeometry above. Avoid
        // hashing that geometry and building a map for every animation frame.
        const auto remaining = [](const Batch& b) {
            return b.mesh != 0;
        };
        const auto missing = [](const Batch& b) {
            return !b.mesh && !b.vertices.empty() && !b.indices.empty();
        };
        const auto oldIt = std::ranges::find_if(previous, remaining);
        const auto newIt = std::ranges::find_if(next, missing);
        if (oldIt != previous.end() && newIt != next.end() &&
            (oldIt - previous.begin() != newIt - next.begin() ||
             std::any_of(oldIt + 1, previous.end(), remaining) ||
             std::any_of(newIt + 1, next.end(), missing))) {
            std::unordered_multimap<uint64_t, size_t> candidates;
            candidates.reserve(static_cast<size_t>(previous.end() - oldIt));
            for (size_t i = static_cast<size_t>(oldIt - previous.begin()); i < previous.size(); ++i)
                if (previous[i].mesh)
                    candidates.emplace(GeometryHash(previous[i]), i);
            for (auto& b : next) {
                if (b.mesh || b.vertices.empty() || b.indices.empty())
                    continue;
                const auto [begin, end] = candidates.equal_range(GeometryHash(b));
                for (auto it = begin; it != end; ++it) {
                    auto& a = previous[it->second];
                    if (!SameGeometry(a, b))
                        continue;
                    b.mesh = a.mesh;
                    a.mesh = 0;
                    candidates.erase(it);
                    break;
                }
                if (candidates.empty())
                    break;
            }
        }
        // The remaining batches differ in geometry. Keep same-sized allocations
        // for the active document; the renderer writes only the changed ranges.
        for (size_t i = 0; i < std::min(previous.size(), next.size()); ++i) {
            auto& a = previous[i];
            auto& b = next[i];
            if (a.mesh && !b.mesh && a.vertices.size() == b.vertices.size() &&
                a.indices.size() == b.indices.size() && !b.vertices.empty() && !b.indices.empty() &&
                update(a.mesh, b)) {
                b.mesh = a.mesh;
                a.mesh = 0;
            }
        }
        ReleaseMeshes(previous, release);
    }

    template <class Release>
    void ReconcileMeshes(std::vector<Batch>& previous, std::vector<Batch>& next, Release release) {
        ReconcileMeshes(previous, next, release, [](uint32_t, const Batch&) {
            return false;
        });
    }
}
