#include "world/level/chunk/ChunkSection.hpp"

#include <algorithm>
#include <cstring>
#include <utility>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace perlin {
    // Transpose 8x8 tiles at a fixed z, so that both sides use contiguous loads.
    void SwapOrder(const uint16_t* src, uint16_t* dst) {
#if defined(__SSE2__) || defined(_M_X64)
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; x += 8)
                for (int y = 0; y < 16; y += 8) {
                    const auto row = [&](int i) {
                        return _mm_loadu_si128(
                            reinterpret_cast<const __m128i*>(src + (x + i) * 256 + z * 16 + y));
                    };
                    const auto store = [&](int i, __m128i v) {
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + (y + i) * 256 + z * 16 + x), v);
                    };
                    const auto half = [&](int offset, __m128i a, __m128i b, __m128i c, __m128i d) {
                        const auto ab0 = _mm_unpacklo_epi32(a, b), ab1 = _mm_unpackhi_epi32(a, b);
                        const auto cd0 = _mm_unpacklo_epi32(c, d), cd1 = _mm_unpackhi_epi32(c, d);
                        store(offset, _mm_unpacklo_epi64(ab0, cd0));
                        store(offset + 1, _mm_unpackhi_epi64(ab0, cd0));
                        store(offset + 2, _mm_unpacklo_epi64(ab1, cd1));
                        store(offset + 3, _mm_unpackhi_epi64(ab1, cd1));
                    };
                    half(0, _mm_unpacklo_epi16(row(0), row(1)), _mm_unpacklo_epi16(row(2), row(3)),
                         _mm_unpacklo_epi16(row(4), row(5)), _mm_unpacklo_epi16(row(6), row(7)));
                    half(4, _mm_unpackhi_epi16(row(0), row(1)), _mm_unpackhi_epi16(row(2), row(3)),
                         _mm_unpackhi_epi16(row(4), row(5)), _mm_unpackhi_epi16(row(6), row(7)));
                }
#elif defined(__ARM_NEON)
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; x += 8)
                for (int y = 0; y < 16; y += 8) {
                    const auto rows = [&](int i) {
                        const uint16_t* row = src + (x + i) * 256 + z * 16 + y;
                        return vzipq_u16(vld1q_u16(row), vld1q_u16(row + 4 * 256));
                    };
                    const auto store = [&](int i, uint16x8_t v) {
                        vst1q_u16(dst + (y + i) * 256 + z * 16 + x, v);
                    };
                    const uint16x8x2_t r04 = rows(0), r15 = rows(1), r26 = rows(2), r37 = rows(3);
                    for (int half = 0; half < 2; ++half) {
                        const uint16x8x2_t even = vzipq_u16(r04.val[half], r26.val[half]);
                        const uint16x8x2_t odd = vzipq_u16(r15.val[half], r37.val[half]);
                        for (int pair = 0; pair < 2; ++pair) {
                            const uint16x8x2_t out = vzipq_u16(even.val[pair], odd.val[pair]);
                            store(half * 4 + pair * 2, out.val[0]);
                            store(half * 4 + pair * 2 + 1, out.val[1]);
                        }
                    }
                }
#else
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x)
                for (int y = 0; y < 16; ++y)
                    dst[y * 256 + z * 16 + x] = src[x * 256 + z * 16 + y];
#endif
    }

    void Cells16::Reset() {
        narrow.reset();
        wide.reset();
        palette.clear();
        palette.shrink_to_fit();
    }

    void Cells16::Fill(uint16_t value) {
        wide.reset();
        narrow = std::make_unique<uint8_t[]>(4096);
        std::memset(narrow.get(), 0, 4096);
        palette.assign(1, value);
    }

    void Cells16::Widen() {
        auto out = std::make_unique<uint16_t[]>(4096);
        for (size_t i = 0; i < 4096; i++)
            out[i] = palette[narrow[i]];
        wide = std::move(out);
        narrow.reset();
        palette.clear();
        palette.shrink_to_fit();
    }

    void Cells16::Set(int cell, uint16_t value) {
        if (Empty())
            Fill(0);
        if (wide) {
            wide[static_cast<size_t>(cell)] = value;
            return;
        }
        const auto it = std::ranges::find(palette, value);
        if (it != palette.end()) {
            narrow[static_cast<size_t>(cell)] = static_cast<uint8_t>(it - palette.begin());
            return;
        }
        if (palette.size() < 256) {
            palette.push_back(value);
            narrow[static_cast<size_t>(cell)] = static_cast<uint8_t>(palette.size() - 1);
            return;
        }
        Widen();
        wide[static_cast<size_t>(cell)] = value;
    }

    void Cells16::LoadLayers(const uint16_t* column) {
        uint16_t ids[16];
        size_t used = 0;
        auto indices = std::make_unique_for_overwrite<uint8_t[]>(4096);
        for (int y = 0; y < 16; ++y) {
            const auto slot = std::find(ids, ids + used, column[y]) - ids;
            if (static_cast<size_t>(slot) == used)
                ids[used++] = column[y];
            std::memset(indices.get() + y * 256, static_cast<int>(slot), 256);
        }
        palette.assign(ids, ids + used);
        wide.reset();
        narrow = std::move(indices);
    }

    void Cells16::Load(const uint16_t* cells) {
        static thread_local std::vector<int16_t> slotOf(65536, -1);
        // A narrow palette cannot grow past 256 entries. Build it on
        // the stack, then allocate the exact final size just once.
        uint16_t pal[256];
        size_t used = 0;
        auto idx = std::make_unique_for_overwrite<uint8_t[]>(4096);
        bool fits = true;
        // Most groups use only IDs already in the palette. A missing slot is -1, so a
        // single sign check covers the group. Replay misses in first-occurrence order.
        constexpr size_t group = 8;
        for (size_t i = 0; i < 4096 && fits; i += group) {
            // Long runs of air, stone and water use one table lookup
            // and one eight-byte store. Misses still use the ordered path.
            uint64_t halves[2];
            std::memcpy(halves, cells + i, sizeof(halves));
            if (halves[0] == halves[1] && halves[0] == cells[i] * uint64_t{0x0001000100010001}) {
                const int slot = slotOf[cells[i]];
                if (slot >= 0) {
                    std::memset(idx.get() + i, slot, group);
                    continue;
                }
            }
            int combined = 0;
            for (size_t j = i; j < i + group; ++j) {
                const int slot = slotOf[cells[j]];
                combined |= slot;
                idx[j] = static_cast<uint8_t>(slot);
            }
            if (combined >= 0)
                continue;
            for (size_t j = i; j < i + group; ++j) {
                int16_t& slot = slotOf[cells[j]];
                if (slot < 0) {
                    if (used == 256) {
                        fits = false;
                        break;
                    }
                    slot = static_cast<int16_t>(used);
                    pal[used++] = cells[j];
                }
                idx[j] = static_cast<uint8_t>(slot);
            }
        }
        for (size_t i = 0; i < used; ++i)
            slotOf[pal[i]] = -1;
        if (fits) {
            wide.reset();
            narrow = std::move(idx);
            palette.assign(pal, pal + used);
            return;
        }
        narrow.reset();
        palette.clear();
        wide = std::make_unique_for_overwrite<uint16_t[]>(4096);
        std::memcpy(wide.get(), cells, 4096 * sizeof(uint16_t));
    }

    void Cells16::CopyOut(int cell, int n, uint16_t* out) const {
        if (wide) {
            std::memcpy(out, wide.get() + cell, static_cast<size_t>(n) * sizeof(uint16_t));
            return;
        }
        const uint8_t* src = narrow.get() + cell;
        const uint16_t* pal = palette.data();
        for (int i = 0; i < n; i++)
            out[i] = pal[src[i]];
    }

    bool Cells16::AllZero(int cell, int n) const {
        if (narrow && n > 0) {
            const auto* start = narrow.get() + cell;
            // Each palette value has a unique index, including air.
            return palette[*start] == 0 && std::memcmp(start, start + 1, n - 1) == 0;
        }
        for (int i = 0; i < n; i++)
            if (Get(cell + i) != 0)
                return false;
        return true;
    }

    bool Cells16::Equals(const Cells16& other) const {
        if (Empty() || other.Empty())
            return Empty() && other.Empty();
        if (wide && other.wide)
            return std::memcmp(wide.get(), other.wide.get(), 4096 * sizeof(uint16_t)) == 0;
        if (narrow && other.narrow && palette == other.palette)
            return std::memcmp(narrow.get(), other.narrow.get(), 4096) == 0;
        for (int cell = 0; cell < 4096; ++cell)
            if (Get(cell) != other.Get(cell))
                return false;
        return true;
    }

    size_t Cells16::Bytes() const {
        return (narrow ? 4096 + palette.capacity() * sizeof(uint16_t) : 0) + (wide ? 8192 : 0);
    }

    Cells16 Cells16::Clone() const {
        Cells16 c;
        if (narrow) {
            c.narrow = std::make_unique<uint8_t[]>(4096);
            std::memcpy(c.narrow.get(), narrow.get(), 4096);
            c.palette = palette;
        }
        if (wide) {
            c.wide = std::make_unique<uint16_t[]>(4096);
            std::memcpy(c.wide.get(), wide.get(), 4096 * sizeof(uint16_t));
        }
        return c;
    }

    void Cells16::FillPlain(uint16_t value) {
        Reset();
        wide = std::make_unique_for_overwrite<uint16_t[]>(kCells);
        std::fill_n(wide.get(), kCells, value);
    }

    void Cells16::LoadPlain(const uint16_t* cells) {
        Reset();
        wide = std::make_unique_for_overwrite<uint16_t[]>(kCells);
        std::memcpy(wide.get(), cells, kCells * sizeof(uint16_t));
    }

    void Cells16::Pack() {
        if (wide) {
            const auto plain = std::move(wide);
            Load(plain.get());
        }
    }

    SectionBlocks SectionBlocks::FromWire(const uint16_t* cells, const uint16_t* liquidCells) {
        SectionBlocks out;
        uint16_t local[kCells];
        if (std::memcmp(cells, cells + 1, (kCells - 1) * sizeof(*cells)) == 0) {
            out.uniform = cells[0];
        } else if (std::memcmp(cells, cells + 16, (kCells - 16) * sizeof(*cells)) == 0) {
            // In wire order a flat section repeats the same column 256 times.
            out.blocks.LoadLayers(cells);
        } else {
            SwapOrder(cells, local);
            out.blocks.Load(local);
        }
        if (liquidCells && std::any_of(liquidCells, liquidCells + kCells, [](uint16_t id) {
                return id != 0;
            })) {
            SwapOrder(liquidCells, local);
            out.liquid.Load(local);
        }
        return out;
    }

    SectionBlocks SectionBlocks::FromCells(const uint16_t* cells) {
        SectionBlocks out;
        if (std::memcmp(cells, cells + 1, (kCells - 1) * sizeof(*cells)) == 0)
            out.uniform = cells[0];
        else
            out.blocks.Load(cells);
        return out;
    }

    SectionBlocks SectionBlocks::Clone() const {
        return {blocks.Clone(), liquid.Clone(), uniform};
    }

    bool SectionBlocks::Equals(const SectionBlocks& other) const {
        if (!liquid.Equals(other.liquid))
            return false;
        if (blocks.Empty() && other.blocks.Empty())
            return uniform == other.uniform;
        if (!blocks.Empty() && !other.blocks.Empty())
            return blocks.Equals(other.blocks);
        for (int cell = 0; cell < kCells; ++cell)
            if (Block(cell) != other.Block(cell))
                return false;
        return true;
    }

    void ChunkSection::SetBiomes(const uint8_t* cells) {
        if (std::memcmp(cells, cells + 1, kCells - 1) == 0) {
            FillBiomes(cells[0]);
            return;
        }
        auto mixed = std::make_shared<std::array<uint8_t, kCells>>();
        std::memcpy(mixed->data(), cells, kCells);
        biomes = std::move(mixed);
    }

    bool ChunkSection::EqualsWithBiomes(const ChunkSection& other) const {
        const bool sameBiomes = biomes && other.biomes
                                    ? biomes == other.biomes || *biomes == *other.biomes
                                    : !biomes && !other.biomes && uniformBiome == other.uniformBiome;
        return sameBiomes && Equals(other);
    }

    ChunkSection& OwnSection(SectionPtr& section) {
        if (!section) {
            section = std::make_shared<ChunkSection>();
        } else if (section.use_count() != 1) {
            auto own = std::make_shared<ChunkSection>();
            static_cast<SectionBlocks&>(*own) = section->Clone();
            own->uniformBiome = section->uniformBiome;
            own->biomes = section->biomes;
            section = std::move(own);
        }
        return *section;
    }

    void PackSection(SectionPtr& section) {
        if (!section || (!section->blocks.Plain() && !section->liquid.Plain()))
            return;
        if (section.use_count() == 1) {
            section->blocks.Pack();
            section->liquid.Pack();
            return;
        }
        const auto packed = [](const Cells16& cells) {
            Cells16 out;
            if (const uint16_t* plain = cells.Plain())
                out.Load(plain);
            else
                out = cells.Clone();
            return out;
        };
        auto own = std::make_shared<ChunkSection>();
        own->blocks = packed(section->blocks);
        own->liquid = packed(section->liquid);
        own->uniform = section->uniform;
        own->uniformBiome = section->uniformBiome;
        own->biomes = section->biomes;
        section = std::move(own);
    }
}
