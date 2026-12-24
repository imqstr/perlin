#pragma once
#include "client/systems/renderer/gpu/terrain/TerrainRecordSummary.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <vector>

namespace perlin::gpu {
    // Cached bounds for the actual records in each indirect bucket. The GPU
    // still performs section-level culling. This only skips submissions that
    // provably cannot contain a visible command.
    class NearStreamPlan {
    public:
        static constexpr float kNearSquared = 1600.0f;
        static constexpr float kNearLimit = kNearSquared * 1.01f + 1.0f;
        static constexpr float kFarLimit = kNearSquared * 0.99f - 1.0f;

        void Invalidate() {
            valid = frameValid = false;
        }
        bool Matches(size_t records, uint32_t buckets, uint32_t layers, uint32_t solidSlot) const {
            return valid && recordCount == records && bounds.size() == buckets && layerCount == layers &&
                   solid == solidSlot;
        }

        template <class Record>
        void Rebuild(std::span<const Record> records, uint32_t buckets, uint32_t layers, uint32_t solidSlot) {
            Invalidate();
            bounds.resize(buckets);
            for (auto& b : bounds) {
                b.limitValid = false;
                b.count = 0;
                b.finite = true;
                b.indices.clear();
            }
            for (size_t i = 0; i < records.size(); ++i) {
                const auto& r = records[i];
                if (r.bucket >= buckets)
                    continue;
                auto& b = bounds[r.bucket];
                const std::array<float, 3> lo{r.minX, r.minY, r.minZ}, hi{r.maxX, r.maxY, r.maxZ};
                for (size_t axis = 0; axis < 3; ++axis) {
                    if (!std::isfinite(lo[axis]) || !std::isfinite(hi[axis]) || lo[axis] > hi[axis])
                        b.finite = false;
                    if (!b.count) {
                        b.lo[axis] = b.maxLo[axis] = lo[axis];
                        b.hi[axis] = b.minHi[axis] = hi[axis];
                    } else {
                        b.lo[axis] = std::min(b.lo[axis], lo[axis]);
                        b.hi[axis] = std::max(b.hi[axis], hi[axis]);
                        b.maxLo[axis] = std::max(b.maxLo[axis], lo[axis]);
                        b.minHi[axis] = std::min(b.minHi[axis], hi[axis]);
                    }
                }
                ++b.count;
                if (layers && r.bucket % layers == solidSlot)
                    b.indices.push_back(static_cast<uint32_t>(i));
            }
            recordCount = records.size();
            layerCount = layers;
            solid = solidSlot;
            valid = true;
        }

        template <class Record>
        void Update(std::span<const Record> records, const float camera[3], bool split,
                    const float (*planes)[4] = nullptr) {
            if (frameValid && lastSplit == split && lastHasPlanes == (planes != nullptr) &&
                std::memcmp(lastCamera.data(), camera, sizeof(float) * 3) == 0 &&
                (!planes || std::memcmp(lastPlanes.data(), planes, sizeof(float) * 24) == 0))
                return;
            std::memcpy(lastCamera.data(), camera, sizeof(float) * 3);
            if (planes)
                std::memcpy(lastPlanes.data(), planes, sizeof(float) * 24);
            lastHasPlanes = planes != nullptr;
            lastSplit = split;
            frameValid = true;
            mayNear.assign(bounds.size(), 0);
            mayFar.assign(bounds.size(), 0);
            mayDraw.assign(bounds.size(), 0);
            const bool cameraFinite =
                std::isfinite(camera[0]) && std::isfinite(camera[1]) && std::isfinite(camera[2]);
            for (size_t i = 0; i < bounds.size(); ++i) {
                const auto& b = bounds[i];
                if (!b.count)
                    continue;
                if (b.finite && planes && Outside(b, planes))
                    continue;
                mayDraw[i] = 1;
                if (!split || b.indices.empty())
                    continue;
                if (!b.finite || !cameraFinite) {
                    mayNear[i] = mayFar[i] = 1;
                    continue;
                }
                // Distance to the union is a lower bound; maximum of the
                // per-axis distances is an upper bound on every record.
                const float lower = Distance(b.lo, b.hi, camera);
                const float upper = Distance(b.maxLo, b.minHi, camera);
                if (lower > kNearLimit) {
                    mayFar[i] = 1;
                    continue;
                }
                if (upper < kFarLimit) {
                    mayNear[i] = 1;
                    continue;
                }
                // Ambiguous buckets use the original per-record test. Only
                // visit solid records of this bucket; stop once both are possible.
                for (uint32_t index : b.indices) {
                    const auto& r = records[index];
                    const float d2 = Distance({r.minX, r.minY, r.minZ}, {r.maxX, r.maxY, r.maxZ}, camera);
                    mayNear[i] |= d2 <= kNearLimit;
                    mayFar[i] |= d2 >= kFarLimit;
                    if (mayNear[i] && mayFar[i])
                        break;
                }
            }
        }

        // ExecuteIndirect takes an upper bound even when a count buffer is
        // provided. Avoid advertising the full page twice for split streams.
        template <class Record> void UpdateCommandBounds(std::span<const Record> records) {
            if (!valid || !frameValid || !lastSplit)
                return;
            for (size_t i = 0; i < bounds.size(); ++i) {
                auto& b = bounds[i];
                if (!mayNear[i] || !mayFar[i] || !b.finite)
                    continue;
                const auto* camera = lastCamera.data();
                if (b.limitValid && Distance(b.anchor, b.anchor, camera) <= 16.f)
                    continue;
                b.limitValid = false;
                if (!std::isfinite(camera[0]) || !std::isfinite(camera[1]) || !std::isfinite(camera[2]))
                    continue;
                uint64_t close = 0, distant = 0;
                for (uint32_t index : b.indices) {
                    const auto& r = records[index];
                    const float d2 = Distance({r.minX, r.minY, r.minZ}, {r.maxX, r.maxY, r.maxZ}, camera);
                    const auto commands = TerrainRecordCommandBound(r.flags, r.faces);
                    // Distance to a box changes by at most the camera movement.
                    // Allow four blocks of travel plus one for rounding at 40.
                    if (d2 <= 45.f * 45.f)
                        close += commands;
                    if (d2 >= 35.f * 35.f)
                        distant += commands;
                }
                b.nearLimit = static_cast<uint32_t>(std::min<uint64_t>(close, UINT32_MAX));
                b.farLimit = static_cast<uint32_t>(std::min<uint64_t>(distant, UINT32_MAX));
                b.anchor = lastCamera;
                b.limitValid = true;
            }
        }

        uint32_t CommandLimit(uint32_t bucket, bool nearStream, uint32_t full) const {
            if (!valid || !frameValid || !lastSplit || bucket >= bounds.size() || !mayNear[bucket] ||
                !mayFar[bucket])
                return full;
            const auto& b = bounds[bucket];
            const auto limit = nearStream ? b.nearLimit : b.farLimit;
            return b.limitValid && limit ? std::min(limit, full) : full;
        }

        // A streaming frame may replace records again immediately. Use the
        // original one-pass planner while edits are arriving; do not build
        // and discard the more expensive spatial index on every mesh upload.
        template <class Record>
        void BuildUncached(std::span<const Record> records, const float camera[3], uint32_t buckets,
                           uint32_t layers, uint32_t solidSlot, bool split) {
            Invalidate();
            mayDraw.assign(buckets, 1);
            mayNear.assign(buckets, 0);
            mayFar.assign(buckets, 0);
            if (!split || !layers)
                return;
            for (const auto& r : records) {
                if (r.bucket >= buckets || r.bucket % layers != solidSlot ||
                    (mayNear[r.bucket] && mayFar[r.bucket]))
                    continue;
                const float d2 = Distance({r.minX, r.minY, r.minZ}, {r.maxX, r.maxY, r.maxZ}, camera);
                mayNear[r.bucket] |= !(d2 > kNearLimit);
                mayFar[r.bucket] |= !(d2 < kFarLimit);
            }
        }

        template <class Record>
        void Build(std::span<const Record> records, const float camera[3], uint32_t buckets, uint32_t layers,
                   uint32_t solidSlot) {
            Rebuild(records, buckets, layers, solidSlot);
            Update(records, camera, true);
        }
        bool Near(uint32_t bucket) const {
            return bucket >= mayNear.size() || mayNear[bucket];
        }
        bool Far(uint32_t bucket) const {
            return bucket >= mayFar.size() || mayFar[bucket];
        }
        bool MayDraw(uint32_t bucket) const {
            return bucket >= mayDraw.size() || mayDraw[bucket];
        }
        bool MayDrawInPlanes(uint32_t bucket, const float (*planes)[4]) const {
            if (!valid || bucket >= bounds.size())
                return true;
            const auto& b = bounds[bucket];
            return b.count && (!b.finite || !planes || !Outside(b, planes));
        }

    private:
        struct Bounds {
            std::array<float, 3> lo{}, hi{}, maxLo{}, minHi{};
            std::vector<uint32_t> indices;
            size_t count = 0;
            std::array<float, 3> anchor{};
            uint32_t nearLimit = 0, farLimit = 0;
            bool finite = true, limitValid = false;
        };
        static float Distance(const std::array<float, 3>& lo, const std::array<float, 3>& hi,
                              const float c[3]) {
            const float dx = std::max({lo[0] - c[0], c[0] - hi[0], 0.0f});
            const float dy = std::max({lo[1] - c[1], c[1] - hi[1], 0.0f});
            const float dz = std::max({lo[2] - c[2], c[2] - hi[2], 0.0f});
            return dx * dx + dy * dy + dz * dz;
        }
        static bool Outside(const Bounds& b, const float (*planes)[4]) {
            for (size_t i = 0; i < 6; ++i) {
                const auto& p = planes[i];
                double support = p[3], magnitude = std::abs(double(p[3]));
                for (size_t axis = 0; axis < 3; ++axis) {
                    const double term = double(p[axis]) * (p[axis] >= 0 ? b.hi[axis] : b.lo[axis]);
                    support += term;
                    // Bound the rounding error of *any* contained section,
                    // not just the union's positive support vertex.
                    magnitude += std::abs(double(p[axis])) *
                                 std::max(std::abs(double(b.lo[axis])), std::abs(double(b.hi[axis])));
                }
                const double margin = magnitude * (32 * std::numeric_limits<float>::epsilon()) + 0.001;
                // Keep near-plane and large-coordinate cancellation cases.
                if (std::isfinite(margin) && magnitude < std::numeric_limits<float>::max() &&
                    support < -margin)
                    return true;
            }
            return false;
        }
        std::vector<Bounds> bounds;
        std::vector<uint8_t> mayNear, mayFar, mayDraw;
        size_t recordCount = 0;
        uint32_t layerCount = 0, solid = 0;
        std::array<float, 3> lastCamera{};
        std::array<float, 24> lastPlanes{};
        bool valid = false, frameValid = false, lastSplit = false, lastHasPlanes = false;
    };
}
