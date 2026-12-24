#pragma once
#include <conduit/shader_library.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <span>
#include <unordered_map>
#include <vector>

namespace perlin::gpu {

    class UniformStore {
    public:
        static constexpr int kMaxFloats = 32;

        int Id(std::string_view name) {

            const auto it = ids.find(name);
            if (it != ids.end())
                return it->second;
            const int id = static_cast<int>(values.size());
            values.emplace_back();
            values.back().fill(0.0f);
            revisions.push_back(0);
            ids.emplace(std::string(name), id);
            return id;
        }

        void Set(int id, const float* v, int count) {
            auto& slot = values[static_cast<size_t>(id)];
            if (std::memcmp(slot.data(), v, sizeof(float) * static_cast<size_t>(count)) == 0)
                return;
            std::memcpy(slot.data(), v, sizeof(float) * static_cast<size_t>(count));
            Changed(id);
        }

        void SetI(int id, const int32_t* v, int count) {
            auto& slot = values[static_cast<size_t>(id)];
            if (std::memcmp(slot.data(), v, sizeof(int32_t) * static_cast<size_t>(count)) == 0)
                return;
            std::memcpy(slot.data(), v, sizeof(int32_t) * static_cast<size_t>(count));
            Changed(id);
        }
        void SetI(std::string_view name, const int32_t* v, int count) {
            SetI(Id(name), v, count);
        }
        void SetI(std::string_view name, int32_t v) {
            SetI(Id(name), &v, 1);
        }
        void Set(std::string_view name, const float* v, int count) {
            Set(Id(name), v, count);
        }
        void Vec4(std::string_view name, float x, float y, float z, float w) {
            const float v[4] = {x, y, z, w};
            Set(Id(name), v, 4);
        }

        void Mat4(int id, const float* columnMajor) {
            float t[16];
            for (int r = 0; r < 4; r++)
                for (int c = 0; c < 4; c++)
                    t[r * 4 + c] = columnMajor[c * 4 + r];
            Set(id, t, 16);
        }
        void Mat4(std::string_view name, const float* columnMajor) {
            Mat4(Id(name), columnMajor);
        }

        const float* Get(int id) const {
            return values[static_cast<size_t>(id)].data();
        }
        uint64_t Version() const {
            return version;
        }

        struct Entry {
            int id;
            uint32_t offset;
            uint32_t bytes;
        };
        struct Binder {
            std::vector<Entry> entries;
            // Index a bounded window of the store's dense IDs. Unusually sparse
            // programs and manually assembled binders use the full reduction.
            std::vector<uint64_t> dependencies;
            size_t firstWord = 0;
            bool overlapping = false;
            uint32_t bytes = 0;
            // The slice as last written; Write only replaces the members that changed since.
            mutable std::vector<uint8_t> block;
            mutable uint64_t written = 0;
            mutable uint64_t checked = 0, revision = 0;
            mutable uint32_t builtinMask = 0;
            mutable bool builtinMaskReady = false;
            uint32_t BuiltinMask(std::span<const int> ids) const {
                if (!builtinMaskReady) {
                    for (size_t i = 0; i < ids.size(); ++i)
                        if (std::ranges::any_of(entries, [&](const Entry& e) {
                                return e.id == ids[i];
                            }))
                            builtinMask |= 1u << i;
                    builtinMaskReady = true;
                }
                return builtinMask;
            }
        };

        const Binder& For(const conduit::program_info& program, int index) {
            if (binders.size() <= static_cast<size_t>(index))
                binders.resize(static_cast<size_t>(index) + 1);
            Binder& b = binders[static_cast<size_t>(index)];
            if (b.bytes == 0 && b.entries.empty() && program.uniform_bytes) {
                b.bytes = program.uniform_bytes;
                b.entries.reserve(program.uniforms.size());
                size_t first = values.size(), last = 0;
                uint32_t end = 0;
                b.block.resize(b.bytes);
                for (const conduit::uniform_member& m : program.uniforms) {

                    const uint32_t bytes = std::min<uint32_t>(m.bytes, kMaxFloats * 4);
                    const int id = Id(m.name);
                    b.entries.push_back({id, m.offset, bytes});
                    first = std::min(first, static_cast<size_t>(id));
                    last = std::max(last, static_cast<size_t>(id));
                    b.overlapping |= m.offset < end;
                    end = std::max(end, m.offset + bytes);
                }
                b.firstWord = first / 64;
                if (!b.entries.empty() && last / 64 - b.firstWord < 16) {
                    b.dependencies.resize(last / 64 - b.firstWord + 1);
                    for (const Entry& e : b.entries)
                        b.dependencies[e.id / 64 - b.firstWord] |= uint64_t{1} << (e.id % 64);
                }
            }
            return b;
        }

        // Global writes are common between different programs. Reuse a slice
        // when none of the uniforms read by this particular program changed.
        uint64_t Revision(const Binder& b) const {
            if (b.checked != version) {
                const uint64_t changes = version - b.checked;
                // Most draws change only a few uniforms. Scan recent writes
                // newest first, rather than revisiting a large reflection list.
                // Fall back to the original revision reduction after a long gap.
                if (b.checked != 0 && !b.dependencies.empty() && changes <= recent.size() &&
                    changes < b.entries.size()) {
                    for (uint64_t n = 0; n < changes; ++n) {
                        const uint64_t v = version - n;
                        const size_t id = static_cast<size_t>(recent[v % recent.size()]);
                        const size_t word = id / 64 - b.firstWord;
                        if (word < b.dependencies.size() &&
                            (b.dependencies[word] & (uint64_t{1} << (id % 64)))) {
                            b.revision = v;
                            break;
                        }
                    }
                } else {
                    uint64_t r = 0;
                    for (const Entry& e : b.entries)
                        r = std::max(r, revisions[static_cast<size_t>(e.id)]);
                    b.revision = r;
                }
                b.checked = version;
            }
            return b.revision;
        }

        void Write(const Binder& b, uint8_t* dst) const {
            for (const Entry& e : b.entries)
                if (b.overlapping || revisions[static_cast<size_t>(e.id)] > b.written)
                    std::memcpy(b.block.data() + e.offset, values[static_cast<size_t>(e.id)].data(), e.bytes);
            b.written = version;
            std::memcpy(dst, b.block.data(), b.bytes);
        }

        void ForgetBinders() {
            binders.clear();
        }

    private:
        void Changed(int id) {
            revisions[static_cast<size_t>(id)] = ++version;
            recent[version % recent.size()] = id;
        }
        struct NameHash {
            using is_transparent = void;
            size_t operator()(std::string_view v) const {
                return std::hash<std::string_view>{}(v);
            }
        };
        std::unordered_map<std::string, int, NameHash, std::equal_to<>> ids;
        std::vector<std::array<float, kMaxFloats>> values;
        std::vector<Binder> binders;
        std::vector<uint64_t> revisions;
        uint64_t version = 1;
        std::array<int, 16> recent{};
    };
}
