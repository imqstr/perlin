#pragma once
#include <array>
#include <bit>
#include <string_view>
#include <cstddef>
#include <vector>
#include <utility>
#include <cstdint>
#include <cstring>
#include <span>
#include <algorithm>
#include <cmath>
#include <limits>

namespace perlin::gpu {
    // With depth testing disabled, scene draws cannot update depth. Keep
    // an attachment for depth-only passes and explicit fragment depth.
    constexpr bool PackAttachDepth(bool depthTest, bool hasColor, bool fragmentDepth) {
        return depthTest || !hasColor || fragmentDepth;
    }

    constexpr bool PackExternalDepthWrite(bool test, bool write, bool glint) {
        return test && write && !glint;
    }

    // Every pipeline in the pass must agree with a read-only depth attachment.
    struct PackDepthUsage {
        bool tests = false;
        bool writes = false;

        constexpr void add(bool test, bool write) {
            tests |= test;
            writes |= test && write;
        }
        constexpr bool canSample(bool supported, bool fragmentDepth) const {
            return supported && tests && !writes && !fragmentDepth;
        }
    };

    // A previous-frame snapshot must survive shadow rasterization if the
    // shadow shaders themselves read it. Other passes see the same base
    // and mip contents when there is no water draw after the snapshot.
    constexpr bool PackShareShadowDepth(bool snapshot, bool readsHistory, bool waterDraw, bool baseMips,
                                        bool snapshotMips) {
        return snapshot && !readsHistory && !waterDraw && baseMips == snapshotMips;
    }

    // depthtex2 is captured before the hand and depthtex1 after it. Both
    // targets have the same format, extent and single mip level.
    constexpr bool PackShareDepth(bool first, bool second, bool hand, bool glint) {
        return first && second && !hand && !glint;
    }

    template <class Draw>
    bool PackHandWritesDepth(const std::vector<Draw>& draws, std::span<const size_t> indices) {
        return std::ranges::any_of(indices, [&](size_t i) {
            const auto& d = draws[i];
            return !d.shadowOnly && PackExternalDepthWrite(d.depthTest, d.depthWrite, d.glintBlend);
        });
    }

    // A GLSL storage block requires the "buffer" keyword. Accept false
    // positives in comments and keep synchronization for macro construction.
    constexpr bool PackMayUseBuffers(std::string_view text) {
        if (text.contains("##") || text.contains("\\\n") || text.contains("\\\r"))
            return true;
        const auto ident = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        };
        constexpr size_t keywordLength = std::string_view("buffer").size();
        for (size_t pos = text.find("buffer"); pos != text.npos;
             pos = text.find("buffer", pos + keywordLength))
            if ((!pos || !ident(text[pos - 1])) &&
                (pos + keywordLength == text.size() || !ident(text[pos + keywordLength])))
                return true;
        return false;
    }

    // The pack owns its own depth. Only convert it to reversed screen
    // depth for a real downstream consumer. Unknown plans stay conservative.
    constexpr bool PackNeedsScreenDepth(bool generate, bool directPlan, bool worldDraws,
                                        bool otherDepthConsumer) {
        return generate || !directPlan || worldDraws || otherDepthConsumer;
    }

    // Unassigned sampler slots all point at the same white texture. Only its
    // first occurrence needs a transition, even when a shader uses sparse slots.
    template <size_t Slots> class PackSamplerSlots {
        static_assert(Slots > 0 && Slots < 64);
        uint64_t assigned = 0;

    public:
        void include(unsigned slot) {
            if (slot < Slots)
                assigned |= uint64_t{1} << slot;
        }
        template <class Visit> void visit(Visit&& emit) const {
            auto mask = assigned;
            const auto firstEmpty = static_cast<unsigned>(std::countr_one(assigned));
            if (firstEmpty < Slots)
                mask |= uint64_t{1} << firstEmpty;
            while (mask) {
                emit(static_cast<size_t>(std::countr_zero(mask)));
                mask &= mask - 1;
            }
        }
    };

    // One scratch table per recording thread. A pass may see thousands
    // of skins in arbitrary order. Only growth relocates existing entries.
    template <class Program, class Handle> class PackTextureTable {
        struct Entry {
            const Program* program{};
            uint64_t texture{};
            Handle group{};
            uint32_t pass{};
        };
        std::vector<Entry> entries;
        size_t used = 0;
        uint32_t pass = 1;

        Entry& find(const Program* program, uint64_t texture) {
            uint64_t hash = texture ^ (reinterpret_cast<uintptr_t>(program) >> 3);
            hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9ULL;
            hash = (hash ^ (hash >> 27)) * 0x94d049bb133111ebULL;
            // Capacity starts at a power of two and doubles at half occupancy.
            size_t probe = static_cast<size_t>(hash ^ (hash >> 31));
            for (;;) {
                auto& entry = entries[probe++ & (entries.size() - 1)];
                if (entry.pass != pass || (entry.program == program && entry.texture == texture))
                    return entry;
            }
        }

    public:
        void clear() {
            used = 0;
            if (++pass == 0) {
                for (auto& entry : entries)
                    entry.pass = 0;
                pass = 1;
            }
        }
        template <class Make> Handle get(const Program* program, uint64_t texture, Make make) {
            if (entries.empty())
                entries.resize(16);
            Entry* slot = &find(program, texture);
            if (slot->pass == pass)
                return slot->group;
            if (used >= entries.size() / 2) {
                auto previous = std::move(entries);
                entries.resize(previous.size() * 2);
                for (const auto& entry : previous)
                    if (entry.pass == pass)
                        find(entry.program, entry.texture) = entry;
                slot = &find(program, texture);
            }
            *slot = {program, texture, make(), pass};
            ++used;
            return slot->group;
        }
    };

    // Small exact-key cache for hot descriptor sets. Never owns GPU resources;
    // invalidate with the owning cache. Most recently used first, no heap allocation.
    template <class Key, class Value, std::size_t Count = 4> class PackRecent {
        static_assert(Count > 0);
        struct Entry {
            Key key{};
            Value value{};
        };
        std::array<Entry, Count> entries{};
        // Reorder indices so alternating materials never move full texture arrays.
        std::array<std::size_t, Count> order{};
        std::size_t used = 0;

        void promote(std::size_t index) {
            const auto slot = order[index];
            for (; index > 0; --index)
                order[index] = order[index - 1];
            order[0] = slot;
        }

    public:
        void clear() {
            used = 0;
        }
        bool get(const Key& key, Value& value) {
            for (std::size_t i = 0; i < used; ++i) {
                const auto& entry = entries[order[i]];
                if (entry.key == key) {
                    value = entry.value;
                    if (i)
                        promote(i);
                    return true;
                }
            }
            return false;
        }
        void put(const Key& key, Value value) {
            for (std::size_t i = 0; i < used; ++i) {
                auto& entry = entries[order[i]];
                if (entry.key == key) {
                    entry.value = value;
                    promote(i);
                    return;
                }
            }
            insertAfterMiss(key, value);
        }

        // A failed lookup already compared all keys in this cache.
        void insertAfterMiss(const Key& key, Value value) {
            if (used < Count) {
                order[used] = used;
                ++used;
            }
            promote(used - 1);
            auto& entry = entries[order[0]];
            entry.key = key;
            entry.value = value;
        }
    };

    // Frame constants between draw registers cannot change before the program's
    // reuse cache is cleared. Plan the disjoint ranges once at shader creation.
    class PackDrawRegisters {
        struct Range {
            size_t first, end;
        };
        std::vector<Range> ranges;
        static constexpr size_t floatsPerRegister = 4;

    public:
        void include(size_t first, size_t count) {
            if (!count)
                return;
            Range merged{first, first + count};
            auto pos = ranges.begin();
            while (pos != ranges.end() && pos->end < first)
                ++pos;
            while (pos != ranges.end() && pos->first <= merged.end) {
                merged.first = std::min(merged.first, pos->first);
                merged.end = std::max(merged.end, pos->end);
                pos = ranges.erase(pos);
            }
            ranges.insert(pos, merged);
        }

        std::span<const float> key(std::span<const float> block, std::span<float> scratch) const {
            if (ranges.empty() || ranges.back().end > block.size() / floatsPerRegister)
                return block;
            const size_t start = ranges.front().first * floatsPerRegister;
            const size_t length = ranges.back().end * floatsPerRegister - start;
            if (length <= scratch.size() || ranges.size() == 1)
                return block.subspan(start, length);

            size_t used = 0;
            for (const auto& range : ranges) {
                const size_t size = (range.end - range.first) * floatsPerRegister;
                if (size > scratch.size() - used)
                    return {};
                std::memcpy(scratch.data() + used, block.data() + range.first * floatsPerRegister,
                            size * sizeof(float));
                used += size;
            }
            return scratch.first(used);
        }
    };

    // Exact-byte uniform reuse within one GPU frame. Ring offsets never survive
    // a frame change. Only small register blocks participate; no hash collision
    // can substitute the wrong draw constants (including NaNs and signed zero).
    template <class Slice, std::size_t Count = 4, std::size_t MaxFloats = 256> class PackUniformReuse {
        struct Entry {
            std::array<float, MaxFloats> regs{};
            std::size_t size = 0;
            Slice slice{};
        };
        std::array<Entry, Count> entries{};
        std::size_t next = 0, used = 0;
        uint64_t frame = 0;

        // A frame change invalidates ring offsets even when this key cannot be cached.
        void beginFrameIfNeeded(uint64_t frameId) {
            if (frame != frameId) {
                clear();
                frame = frameId;
            }
        }

    public:
        using Scratch = std::array<float, MaxFloats>;

        void clear() {
            next = used = 0;
        }
        bool get(uint64_t frameId, std::span<const float> regs, Slice& out) {
            beginFrameIfNeeded(frameId);
            if (regs.empty() || regs.size() > MaxFloats)
                return false;
            for (std::size_t n = 0; n < used; ++n) {
                const auto& e = entries[(next + Count - 1 - n) % Count];
                if (e.size == regs.size() &&
                    std::memcmp(e.regs.data(), regs.data(), regs.size_bytes()) == 0) {
                    out = e.slice;
                    return true;
                }
            }
            return false;
        }
        void put(uint64_t frameId, std::span<const float> regs, Slice slice) {
            beginFrameIfNeeded(frameId);
            if (regs.empty() || regs.size() > MaxFloats)
                return;
            auto& e = entries[next];
            std::memcpy(e.regs.data(), regs.data(), regs.size_bytes());
            e.size = regs.size();
            e.slice = slice;
            next = (next + 1) % Count;
            if (used < Count)
                ++used;
        }
    };

    // Plane support of an AABB replaces eight clip-space corner transforms.
    // Retain boxes near a plane (or with invalid input), never falsely cull them.
    inline bool PackBoxOutside(const std::array<double, 4>& plane, const std::array<float, 3>& lo,
                               const std::array<float, 3>& hi) {
        double maximum = plane[3];
        double magnitude = std::abs(plane[3]);
        for (std::size_t i = 0; i < 3; ++i) {
            const double a = plane[i] * lo[i], b = plane[i] * hi[i];
            if (!std::isfinite(a) || !std::isfinite(b))
                return false;
            maximum += std::max(a, b);
            magnitude += std::max(std::abs(a), std::abs(b));
        }
        return std::isfinite(maximum) &&
               maximum < -std::max(1.0e-6, magnitude * 8.0 * std::numeric_limits<float>::epsilon());
    }

    // A scene-only attachment never needs an alternate texture. A write
    // still needs one when a flip override keeps the main target selected.
    template <size_t N, class Targets, class Overrides>
    constexpr void PlanPackAlternates(std::array<bool, N>& mask, const Targets& targets,
                                      const Overrides& overrides) {
        for (int index : targets)
            if (index >= 0 && static_cast<size_t>(index) < N)
                mask[static_cast<size_t>(index)] = true;
        for (const auto& [index, flip] : overrides)
            if (flip && index >= 0 && static_cast<size_t>(index) < N)
                mask[static_cast<size_t>(index)] = true;
    }

    // Iris applies two flips for an explicit true on a written target.
    // Even when the flips cancel, a flipped buffer retires its texture override.
    template <std::size_t Count, class Attachments, class Overrides>
    constexpr std::array<bool, Count> PackFlipMask(const Attachments& written, const Overrides& overrides,
                                                   std::array<bool, Count>* flippedBefore = nullptr) {
        std::array<bool, Count> mask{};
        for (int index : written) {
            if (index < 0 || static_cast<std::size_t>(index) >= Count)
                continue;
            const auto override = overrides.find(index);
            if (override != overrides.end() && !override->second)
                continue;
            mask[index] = true;
            if (flippedBefore)
                (*flippedBefore)[index] = true;
        }
        for (const auto& [index, flip] : overrides) {
            if (!flip || index < 0 || static_cast<std::size_t>(index) >= Count)
                continue;
            mask[index] = !mask[index];
            if (flippedBefore)
                (*flippedBefore)[index] = true;
        }
        return mask;
    }

    // Only a normal draw can expose a non-aliased alternate without explicit
    // flips. In that case its first render pass can perform its clear on load.
    constexpr bool PackDeferClear(bool clearEveryFrame, bool alternate, bool image, bool explicitFlip) {
        return clearEveryFrame && alternate && !image && !explicitFlip;
    }

    constexpr bool PackNeedsClear(bool clearEveryFrame, bool undefined) {
        return clearEveryFrame || undefined;
    }

    // Repeated sampler slots often alias the same white/default texture.
    // A read-only transition is needed once per handle, not once per sampler.
    template <class Transition, class Handle, class State>
    void AppendPackRead(std::vector<Transition>& reads, Handle texture, State state) {
        for (const auto& entry : reads)
            if (entry.texture == texture && entry.to == state)
                return;
        reads.push_back({texture, state});
    }

    template <class Draw, std::size_t Count>
    void BucketPackDraws(const std::vector<Draw>& draws,
                         std::array<std::vector<std::size_t>, Count>& buckets) {
        for (auto& bucket : buckets)
            bucket.clear();
        for (std::size_t i = 0; i < draws.size(); ++i) {
            const auto kind = static_cast<std::size_t>(draws[i].kind);
            if (draws[i].count && kind < Count)
                buckets[kind].push_back(i);
        }
    }
}
