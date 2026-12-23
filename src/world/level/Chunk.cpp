#include "world/level/Level.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace perlin {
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
#if defined(__SSE2__) || defined(_M_X64)
            // Long runs of air, stone and water use one table lookup
            // and one eight-byte store. Misses still use the ordered path.
            const auto values = _mm_loadu_si128(reinterpret_cast<const __m128i*>(cells + i));
            const auto repeated = _mm_set1_epi16(static_cast<int16_t>(cells[i]));
            if (_mm_movemask_epi8(_mm_cmpeq_epi16(values, repeated)) == 0xffff) {
                const int slot = slotOf[cells[i]];
                if (slot >= 0) {
                    std::memset(idx.get() + i, slot, group);
                    continue;
                }
            }
#endif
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

    Chunk::Section& Chunk::Ensure(int section) {
        auto& slot = sections[section];
        if (!slot) {
            slot = std::make_shared<Section>();
        } else if (slot.use_count() != 1) {
            auto dst = std::make_shared<Section>();
            dst->uniform = slot->uniform;
            dst->uniformBiome = slot->uniformBiome;
            dst->blocks = slot->blocks.Clone();
            dst->liquid = slot->liquid.Clone();
            if (slot->biomes)
                dst->biomes = std::make_unique<std::array<uint8_t, 4096>>(*slot->biomes);
            slot = std::move(dst);
        }
        return *slot;
    }

    Chunk Chunk::Clone() const {
        Chunk c;
        c.javaLight = javaLight;
        c.javaStates = javaStates;
        c.version = version;
        c.borderVersion = borderVersion;
        c.borderLightVersion = borderLightVersion;
        c.incarnation = incarnation;
        c.streaming = streaming;
        c.readyAt = readyAt;
        c.firstSeen = firstSeen;
        c.queued = false;
        c.lodOnly = lodOnly;
        c.sections = sections;
        return c;
    }

    bool Chunk::SectionEquals(int section, const uint16_t* cells, const uint16_t* liquidCells) const {
        const auto& s = sections[static_cast<size_t>(section)];
        if (!s)
            return false;
        bool anyLiquid = false;
        if (liquidCells)
            for (int i = 0; i < 4096 && !anyLiquid; i++)
                anyLiquid = liquidCells[i] != 0;
        if (anyLiquid != !s->liquid.Empty())
            return false;
        for (int x = 0; x < 16; x++)
            for (int z = 0; z < 16; z++)
                for (int y = 0; y < 16; y++) {
                    const int src = x * 256 + z * 16 + y;
                    const int dst = (y * 16 + z) * 16 + x;
                    if (s->Block(dst) != cells[src])
                        return false;
                    if (anyLiquid && s->liquid.Get(dst) != liquidCells[src])
                        return false;
                }
        return true;
    }

    bool Chunk::BiomeSectionEquals(int section, const uint8_t* cells) const {
        const auto& s = sections[static_cast<size_t>(section)];
        if (!s)
            return false;
        if (!s->biomes)
            return cells[0] == s->uniformBiome && std::memcmp(cells, cells + 1, 4095) == 0;
        for (int x = 0; x < 16; x++)
            for (int z = 0; z < 16; z++)
                for (int y = 0; y < 16; y++)
                    if (s->Biome((y * 16 + z) * 16 + x) != cells[x * 256 + z * 16 + y])
                        return false;
        return true;
    }

    size_t Chunk::ApproxBytes() const {
        size_t n = sizeof(Chunk);
        if (javaStates) {
            n += sizeof(JavaChunkStates);
            for (const auto& section : javaStates->wireSections)
                if (section)
                    n += sizeof(JavaChunkStates::Section);
            for (const auto& section : javaStates->sections)
                if (section)
                    n += sizeof(JavaChunkStates::Section);
        }
        for (const auto& s : sections)
            if (s)
                n += sizeof(Section) + s->blocks.Bytes() + s->liquid.Bytes() + (s->biomes ? 4096 : 0);
        return n;
    }

    uint16_t Chunk::Get(int x, int y, int z) const {
        if (!InBounds(x, y, z))
            return 0;
        const auto& s = sections[(y - MIN_Y) >> 4];
        return s ? s->Block(Local(x, y, z)) : 0;
    }

    int Chunk::FindBlockBelowPure(int x, int z, int fromY, const std::function<bool(uint16_t)>& accept,
                                  bool includeLiquid) const {
        // Level supplies local x/z. Retain Get() semantics for other callers.
        int y = std::min(fromY, MIN_Y + HEIGHT - 1);
        if (x < 0 || x >= SIZE || z < 0 || z >= SIZE)
            return y >= MIN_Y && accept(0) ? y : MIN_Y - 1;
        while (y >= MIN_Y) {
            const int section = (y - MIN_Y) >> 4;
            const int bottom = MIN_Y + section * 16;
            const auto& s = sections[section];
            // Rain also stops at the secondary liquid layer, even in uniform air.
            if (includeLiquid && s && !s->liquid.Empty()) {
                int cell = Local(x, y, z);
                for (; y >= bottom; --y, cell -= 256)
                    if (s->liquid.Get(cell) || accept(s->Block(cell)))
                        return y;
                continue;
            }
            if (!s || s->blocks.Empty()) {
                if (accept(s ? s->uniform : 0))
                    return y;
                y = bottom - 1;
                continue;
            }
            // Read only this column, stepping directly between its cells.
            int cell = Local(x, y, z);
            for (; y >= bottom; --y, cell -= 256)
                if (accept(s->blocks.Get(cell)))
                    return y;
        }
        return MIN_Y - 1;
    }

    void Chunk::Set(int x, int y, int z, uint16_t id) {
        if (!InBounds(x, y, z))
            return;
        const int index = (y - MIN_Y) >> 4;
        if (!sections[index] && id == 0)
            return;
        Ensure(index).SetBlock(Local(x, y, z), id);
    }

    uint16_t Chunk::GetLiquid(int x, int y, int z) const {
        if (!InBounds(x, y, z))
            return 0;
        const auto& s = sections[(y - MIN_Y) >> 4];
        return s && !s->liquid.Empty() ? s->liquid.Get(Local(x, y, z)) : 0;
    }

    void Chunk::SetLiquid(int x, int y, int z, uint16_t id) {
        if (!InBounds(x, y, z))
            return;
        const int index = (y - MIN_Y) >> 4;
        if (!sections[index] && id == 0)
            return;
        Section& s = Ensure(index);
        if (s.liquid.Empty()) {
            if (id == 0)
                return;
            s.liquid.Fill(0);
        }
        s.liquid.Set(Local(x, y, z), id);
    }

    void Chunk::ReadLiquid(int x, int z, int yLo, int yHi, uint16_t* out, size_t stride) const {
        for (int y = yLo; y <= yHi; y++) {
            const auto& s = sections[(y - MIN_Y) >> 4];
            if (s && !s->liquid.Empty())
                out[static_cast<size_t>(y - yLo) * stride] = s->liquid.Get(Local(x, y, z));
        }
    }

    uint8_t Chunk::GetBiome(int x, int y, int z) const {
        if (!InBounds(x, y, z))
            return DEFAULT_BIOME;
        const auto& s = sections[(y - MIN_Y) >> 4];
        return s ? s->Biome(Local(x, y, z)) : DEFAULT_BIOME;
    }

    bool Chunk::YRange(int& lo, int& hi) const {
        // Interior layers cannot affect either bound. Search from each end,
        // stopping the reverse scan at the first occupied layer already found.
        const auto boundary = [&](int start, int step, int fallback) {
            for (int i = start; i >= 0 && i < SECTION_COUNT; i += step) {
                const auto& s = sections[i];
                if (!s)
                    continue;
                const int base = MIN_Y + i * 16;
                const int first = step > 0 ? 0 : 15;
                if (s->blocks.Empty()) {
                    if (s->uniform != 0)
                        return base + first;
                    continue;
                }
                for (int layer = first; layer >= 0 && layer < 16; layer += step) {
                    const int y = base + layer;
                    if (y == fallback || !s->blocks.AllZero(layer * 256, 256))
                        return y;
                }
            }
            return fallback;
        };
        const int bottom = boundary(0, 1, MIN_Y - 1);
        if (bottom < MIN_Y)
            return false;
        lo = bottom;
        hi = boundary(SECTION_COUNT - 1, -1, bottom);
        return true;
    }

    void Chunk::ReadColumn(int x, int z, int yLo, int yHi, uint16_t* blocks, uint8_t* biomes,
                           size_t stride) const {
        for (int y = yLo; y <= yHi; y++) {
            const auto& s = sections[(y - MIN_Y) >> 4];
            if (!s)
                continue;
            const int local = Local(x, y, z);
            const size_t out = static_cast<size_t>(y - yLo) * stride;
            blocks[out] = s->Block(local);
            biomes[out] = s->Biome(local);
        }
    }

    void Chunk::CopyRun(int y, int z, int x0, int n, uint16_t* blocks, uint8_t* biomes,
                        uint16_t* liquid) const {
        if (y < MIN_Y || y >= MIN_Y + HEIGHT)
            return;
        const auto& s = sections[(y - MIN_Y) >> 4];
        if (!s)
            return;
        const int local = Local(x0, y, z);
        if (blocks) {
            if (!s->blocks.Empty())
                s->blocks.CopyOut(local, n, blocks);
            else
                std::fill_n(blocks, n, s->uniform);
        }
        if (biomes) {
            if (s->biomes)
                std::memcpy(biomes, s->biomes->data() + local, static_cast<size_t>(n));
            else
                std::memset(biomes, s->uniformBiome, static_cast<size_t>(n));
        }
        if (liquid && !s->liquid.Empty())
            s->liquid.CopyOut(local, n, liquid);
    }

    void Chunk::CopyRows(int y, int z0, int zn, int x0, int n, uint16_t* blocks, size_t zStride) const {
        const auto* s = y >= MIN_Y && y < MIN_Y + HEIGHT ? sections[(y - MIN_Y) >> 4].get() : nullptr;
        if (!s || s->blocks.Empty()) {
            const uint16_t fill = s ? s->uniform : uint16_t(0);
            for (int i = 0; i < zn; i++)
                std::fill_n(blocks + static_cast<size_t>(i) * zStride, n, fill);
            return;
        }
        if (x0 == 0 && n == 16 && zStride == 16 && zn > 0) {
            s->blocks.CopyOut(Local(0, y, z0), zn * 16, blocks);
            return;
        }
        for (int i = 0; i < zn; i++)
            s->blocks.CopyOut(Local(x0, y, z0 + i), n, blocks + static_cast<size_t>(i) * zStride);
    }

    void Chunk::ReadBlocks(int x, int z, int yLo, int yHi, uint16_t* blocks, size_t stride) const {
        for (int y = yLo; y <= yHi; y++) {
            const auto& s = sections[(y - MIN_Y) >> 4];
            if (s)
                blocks[static_cast<size_t>(y - yLo) * stride] = s->Block(Local(x, y, z));
        }
    }

    namespace {
        // Bedrock columns arrive in XZY order. Transpose 8x8 tiles at a
        // fixed Z so both sides of the conversion use contiguous loads.
        void ToYzx(const uint16_t* src, uint16_t* dst) {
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
#else
            for (int z = 0; z < 16; ++z)
                for (int x = 0; x < 16; ++x)
                    for (int y = 0; y < 16; ++y)
                        dst[y * 256 + z * 16 + x] = src[x * 256 + z * 16 + y];
#endif
        }
    }

    Chunk::PreparedSection Chunk::PrepareSection(const uint16_t* cells, const uint16_t* liquidCells) {
        PreparedSection prepared;
        const uint16_t first = cells[0];
        uint16_t local[4096];
        if (std::memcmp(cells, cells + 1, 4095 * sizeof(*cells)) == 0) {
            prepared.uniform = first;
        } else if (std::memcmp(cells, cells + 16, (4096 - 16) * sizeof(*cells)) == 0) {
            // In XZY order a flat section repeats the same vertical column 256 times.
            prepared.blocks.LoadLayers(cells);
        } else {
            ToYzx(cells, local);
            prepared.blocks.Load(local);
        }
        bool any = false;
        if (liquidCells)
            for (int i = 0; i < 4096 && !any; i++)
                any = liquidCells[i] != 0;
        if (!any) {
            return prepared;
        }
        ToYzx(liquidCells, local);
        prepared.liquid.Load(local);
        return prepared;
    }

    Chunk::PreparedSection Chunk::PrepareJavaSection(const uint16_t* cells) {
        PreparedSection prepared;
        if (std::memcmp(cells, cells + 1, 4095 * sizeof(*cells)) == 0)
            prepared.uniform = cells[0];
        else
            prepared.blocks.Load(cells);
        return prepared;
    }

    void Chunk::SetSection(int section, const uint16_t* cells, const uint16_t* liquidCells) {
        SetSection(section, PrepareSection(cells, liquidCells));
    }

    void Chunk::SetSection(int section, PreparedSection&& prepared) {
        auto& slot = sections[section];
        if (!slot && prepared.uniform == 0 && prepared.blocks.Empty() && prepared.liquid.Empty()) {
            // Received air must remain distinguishable from a missing section.
            // Alias static storage without a control block so snapshots never
            // contend on one reference count. Ensure detaches on use_count() != 1.
            static Section air;
            slot = std::shared_ptr<Section>(std::shared_ptr<Section>{}, &air);
            return;
        }
        Section& s = Ensure(section);
        s.blocks = std::move(prepared.blocks);
        s.liquid = std::move(prepared.liquid);
        s.uniform = prepared.uniform;
    }

    bool Chunk::SectionEquals(int section, const PreparedSection& prepared) const {
        const auto& stored = sections[static_cast<size_t>(section)];
        if (!stored || !stored->liquid.Equals(prepared.liquid))
            return false;
        if (stored->blocks.Empty() && prepared.blocks.Empty())
            return stored->uniform == prepared.uniform;
        if (!stored->blocks.Empty() && !prepared.blocks.Empty())
            return stored->blocks.Equals(prepared.blocks);
        for (int cell = 0; cell < 4096; ++cell) {
            const uint16_t value = prepared.blocks.Empty() ? prepared.uniform : prepared.blocks.Get(cell);
            if (stored->Block(cell) != value)
                return false;
        }
        return true;
    }

    void Chunk::SetBiomeSection(int section, const uint8_t* cells) {
        Section& s = Ensure(section);
        const uint8_t first = cells[0];
        if (std::memcmp(cells, cells + 1, 4095) == 0) {
            s.biomes.reset();
            s.uniformBiome = first;
            return;
        }
        if (!s.biomes)
            s.biomes = std::make_unique<std::array<uint8_t, 4096>>();
        for (int x = 0; x < 16; x++)
            for (int z = 0; z < 16; z++)
                for (int y = 0; y < 16; y++)
                    (*s.biomes)[static_cast<size_t>((y * 16 + z) * 16 + x)] = cells[x * 256 + z * 16 + y];
    }

}
