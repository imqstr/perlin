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
    // Consecutive records of one chunk in one bucket.
    struct RecordRun {
        uint32_t offset = 0, count = 0, bucket = 0, commands = 0;
        float minLo = 0, maxLo = 0, minHi = 0, maxHi = 0;
        bool finite = true;
    };
    // All records of a chunk. They share their horizontal extent.
    struct RecordBlock {
        uint32_t start = 0, size = 0;
        std::array<float, 3> lo{}, hi{};
        std::array<RecordRun, 3> runs{};
    };

    template <class Record>
    RecordBlock SummarizeRecords(std::span<const Record> records, uint32_t start) noexcept {
        RecordBlock block{start, static_cast<uint32_t>(records.size())};
        if (records.empty())
            return block;
        const auto finite = [](float lo, float hi) {
            return std::isfinite(lo) && std::isfinite(hi) && lo <= hi;
        };
        const Record& first = records.front();
        block.lo = {first.minX, first.minY, first.minZ};
        block.hi = {first.maxX, first.maxY, first.maxZ};
        RecordRun* run = block.runs.data();
        for (uint32_t i = 0; i < block.size; ++i) {
            const Record& r = records[i];
            if (run->count && r.bucket != run->bucket)
                ++run;
            if (!run->count)
                *run = {i,      0,      r.bucket,
                        0,      r.minY, r.minY,
                        r.maxY, r.maxY, finite(r.minX, r.maxX) && finite(r.minZ, r.maxZ)};
            ++run->count;
            run->commands += TerrainRecordCommandBound(r.flags, r.faces);
            run->minLo = std::min(run->minLo, r.minY);
            run->maxLo = std::max(run->maxLo, r.minY);
            run->minHi = std::min(run->minHi, r.maxY);
            run->maxHi = std::max(run->maxHi, r.maxY);
            run->finite &= finite(r.minY, r.maxY);
            block.lo[1] = std::min(block.lo[1], r.minY);
            block.hi[1] = std::max(block.hi[1], r.maxY);
        }
        return block;
    }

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

        template <class Blocks>
        void Rebuild(const Blocks& blocks, size_t records, uint32_t buckets, uint32_t layers,
                     uint32_t solidSlot) {
            Invalidate();
            bounds.resize(buckets);
            for (auto& b : bounds) {
                b.limitValid = false;
                b.count = 0;
                b.finite = true;
                b.streams.clear();
            }
            for (const auto& [key, block] : blocks)
                for (const RecordRun& run : block.runs) {
                    if (!run.count || run.bucket >= buckets)
                        continue;
                    auto& b = bounds[run.bucket];
                    const std::array<float, 3> lo{block.lo[0], run.minLo, block.lo[2]};
                    const std::array<float, 3> hi{block.hi[0], run.maxHi, block.hi[2]};
                    const std::array<float, 3> maxLo{block.lo[0], run.maxLo, block.lo[2]};
                    const std::array<float, 3> minHi{block.hi[0], run.minHi, block.hi[2]};
                    b.finite &= run.finite;
                    if (!b.count) {
                        b.lo = lo;
                        b.hi = hi;
                        b.maxLo = maxLo;
                        b.minHi = minHi;
                    } else {
                        for (size_t axis = 0; axis < 3; ++axis) {
                            b.lo[axis] = std::min(b.lo[axis], lo[axis]);
                            b.hi[axis] = std::max(b.hi[axis], hi[axis]);
                            b.maxLo[axis] = std::max(b.maxLo[axis], maxLo[axis]);
                            b.minHi[axis] = std::min(b.minHi[axis], minHi[axis]);
                        }
                    }
                    b.count += run.count;
                    if (run.bucket % layers == solidSlot)
                        b.streams.push_back({block.start + run.offset, run.count, run.commands, lo, hi});
                }
            recordCount = records;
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
                if (!split || b.streams.empty())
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
                for (const Stream& stream : b.streams) {
                    AddStreams(records.subspan(stream.first, stream.count), static_cast<uint32_t>(i),
                               stream.lo, stream.hi, camera);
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
                for (const Stream& stream : b.streams) {
                    // Distance to a box changes by at most the camera movement.
                    // Allow four blocks of travel plus one for rounding at 40.
                    if (Distance(stream.lo, stream.hi, camera) > 45.f * 45.f) {
                        distant += stream.commands;
                        continue;
                    }
                    for (const auto& r : records.subspan(stream.first, stream.count)) {
                        const float d2 = Distance({r.minX, r.minY, r.minZ}, {r.maxX, r.maxY, r.maxZ}, camera);
                        const auto commands = TerrainRecordCommandBound(r.flags, r.faces);
                        if (d2 <= 45.f * 45.f)
                            close += commands;
                        if (d2 >= 35.f * 35.f)
                            distant += commands;
                    }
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

        // A streaming frame may replace records again immediately. Do not build
        // and discard the bounds of every bucket on each mesh upload.
        template <class Record, class Blocks>
        void BuildUncached(std::span<const Record> records, const Blocks& blocks, const float camera[3],
                           uint32_t buckets, uint32_t layers, uint32_t solidSlot, bool split) {
            Invalidate();
            mayDraw.assign(buckets, 1);
            mayNear.assign(buckets, 0);
            mayFar.assign(buckets, 0);
            if (!split)
                return;
            for (const auto& [key, block] : blocks)
                for (const RecordRun& run : block.runs) {
                    if (!run.count || run.bucket >= buckets || run.bucket % layers != solidSlot ||
                        (mayNear[run.bucket] && mayFar[run.bucket]))
                        continue;
                    AddStreams(records.subspan(block.start + run.offset, run.count), run.bucket,
                               {block.lo[0], run.minLo, block.lo[2]}, {block.hi[0], run.maxHi, block.hi[2]},
                               camera);
                }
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
        struct Stream {
            uint32_t first, count, commands;
            std::array<float, 3> lo, hi;
        };
        struct Bounds {
            std::array<float, 3> lo{}, hi{}, maxLo{}, minHi{};
            std::vector<Stream> streams;
            size_t count = 0;
            std::array<float, 3> anchor{};
            uint32_t nearLimit = 0, farLimit = 0;
            bool finite = true, limitValid = false;
        };
        // No record is closer than the box around all of them.
        template <class Record>
        void AddStreams(std::span<const Record> records, uint32_t bucket, const std::array<float, 3>& lo,
                        const std::array<float, 3>& hi, const float camera[3]) {
            if (Distance(lo, hi, camera) > kNearLimit) {
                mayFar[bucket] = 1;
                return;
            }
            for (const auto& r : records) {
                const float d2 = Distance({r.minX, r.minY, r.minZ}, {r.maxX, r.maxY, r.maxZ}, camera);
                mayNear[bucket] |= !(d2 > kNearLimit);
                mayFar[bucket] |= !(d2 < kFarLimit);
                if (mayNear[bucket] && mayFar[bucket])
                    return;
            }
        }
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
