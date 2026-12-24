#include "world/level/chunk/ChunkCodec.hpp"

#include "util/VarInt.hpp"

#include <algorithm>
#include <map>
#include <limits>

namespace perlin {
    namespace {

        bool ValidBits(unsigned b) {
            return b == 0 || b == 1 || b == 2 || b == 3 || b == 4 || b == 5 || b == 6 || b == 8 || b == 16;
        }

        size_t WordCount(unsigned bpb) {
            if (bpb == 0)
                return 0;
            unsigned perWord = 32 / bpb;
            return (kCells + perWord - 1) / perWord;
        }

        // Block-storage words are padded independently; indices never straddle words.
        template <unsigned Bits, bool CheckIndices>
        bool ExpandPackedIndices(const PaletteStorage& storage, ChunkCodec::CellIndices& out) {
            constexpr unsigned perWord = 32 / Bits;
            constexpr unsigned fullWords = kCells / perWord;
            constexpr unsigned remainder = kCells % perWord;
            constexpr uint32_t mask = (1u << Bits) - 1u;
            constexpr unsigned requiredWords = fullWords + (remainder != 0);
            if (storage.words.size() < requiredWords)
                return false;
            const size_t paletteSize = storage.palette.size();
            uint16_t* dst = out.data();
            for (unsigned word = 0; word < fullWords; ++word) {
                uint32_t packed = storage.words[word];
                for (unsigned slot = 0; slot < perWord; ++slot) {
                    const uint32_t index = packed & mask;
                    if constexpr (CheckIndices)
                        if (index >= paletteSize)
                            return false;
                    *dst++ = static_cast<uint16_t>(index);
                    packed >>= Bits;
                }
            }
            if constexpr (remainder != 0) {
                uint32_t packed = storage.words[fullWords];
                for (unsigned slot = 0; slot < remainder; ++slot) {
                    const uint32_t index = packed & mask;
                    if constexpr (CheckIndices)
                        if (index >= paletteSize)
                            return false;
                    *dst++ = static_cast<uint16_t>(index);
                    packed >>= Bits;
                }
            }
            return true;
        }

        template <unsigned Bits>
        bool ExpandPackedIndices(const PaletteStorage& storage, ChunkCodec::CellIndices& out) {
            constexpr uint32_t mask = (1u << Bits) - 1u;
            if (storage.palette.size() > mask)
                return ExpandPackedIndices<Bits, false>(storage, out);
            return ExpandPackedIndices<Bits, true>(storage, out);
        }

        PersistentResolver gResolver = nullptr;

        bool NbtString(wire::Reader& r, std::string& out) {
            return r.ReadString(out);
        }

        bool SkipPayload(wire::Reader& r, uint8_t type, int depth);

        bool SkipCompound(wire::Reader& r, int depth) {
            for (;;) {
                uint8_t t = 0;
                if (!r.ReadByte(t))
                    return false;
                if (t == 0)
                    return true;
                std::string k;
                if (!NbtString(r, k) || !SkipPayload(r, t, depth + 1))
                    return false;
            }
        }

        bool SkipPayload(wire::Reader& r, uint8_t type, int depth) {
            if (depth > 32)
                return false;
            switch (type) {
            case 1: {
                uint8_t v;
                return r.ReadByte(v);
            }
            case 2: {
                uint16_t v;
                return r.ReadLE16(v);
            }
            case 3: {
                int32_t v;
                return r.ReadZigzag32(v);
            }
            case 4: {
                int64_t v;
                return r.ReadZigzag64(v);
            }
            case 5: {
                float v;
                return r.ReadLEFloat(v);
            }
            case 6: {
                for (int i = 0; i < 8; i++) {
                    uint8_t b;
                    if (!r.ReadByte(b))
                        return false;
                }
                return true;
            }
            case 7: {
                int32_t n;
                if (!r.ReadZigzag32(n) || n < 0)
                    return false;
                for (int32_t i = 0; i < n; i++) {
                    uint8_t b;
                    if (!r.ReadByte(b))
                        return false;
                }
                return true;
            }
            case 8: {
                std::string s;
                return NbtString(r, s);
            }
            case 9: {
                uint8_t e;
                int32_t n;
                if (!r.ReadByte(e) || !r.ReadZigzag32(n) || n < 0 || (n > 0 && e == 0))
                    return false;
                for (int32_t i = 0; i < n; i++)
                    if (!SkipPayload(r, e, depth + 1))
                        return false;
                return true;
            }
            case 10:
                return SkipCompound(r, depth);
            case 11: {
                int32_t n;
                if (!r.ReadZigzag32(n) || n < 0)
                    return false;
                for (int32_t i = 0; i < n; i++) {
                    int32_t v;
                    if (!r.ReadZigzag32(v))
                        return false;
                }
                return true;
            }
            case 12: {
                int32_t n;
                if (!r.ReadZigzag32(n) || n < 0)
                    return false;
                for (int32_t i = 0; i < n; i++) {
                    int64_t v;
                    if (!r.ReadZigzag64(v))
                        return false;
                }
                return true;
            }
            default:
                return false;
            }
        }

        bool ReadStates(wire::Reader& r, PersistentBlockState& out) {
            for (;;) {
                uint8_t t = 0;
                if (!r.ReadByte(t))
                    return false;
                if (t == 0)
                    return true;
                std::string key;
                if (!NbtString(r, key))
                    return false;
                if (t == 1) {
                    uint8_t v;
                    if (!r.ReadByte(v))
                        return false;
                    out.states.emplace_back(std::move(key), v != 0);
                } else if (t == 3) {
                    int32_t v;
                    if (!r.ReadZigzag32(v))
                        return false;
                    out.states.emplace_back(std::move(key), v);
                } else if (t == 8) {
                    std::string v;
                    if (!NbtString(r, v))
                        return false;
                    out.states.emplace_back(std::move(key), std::move(v));
                } else if (!SkipPayload(r, t, 1)) {
                    return false;
                }
            }
        }

        bool ReadPersistentEntry(wire::Reader& r, PersistentBlockState& out) {
            uint8_t root = 0;
            if (!r.ReadByte(root) || root != 10)
                return false;
            std::string rootName;
            if (!NbtString(r, rootName))
                return false;
            for (;;) {
                uint8_t t = 0;
                if (!r.ReadByte(t))
                    return false;
                if (t == 0)
                    return true;
                std::string k;
                if (!NbtString(r, k))
                    return false;
                if (k == "name" && t == 8) {
                    if (!NbtString(r, out.name))
                        return false;
                } else if (k == "states" && t == 10) {
                    if (!ReadStates(r, out))
                        return false;
                } else if (!SkipPayload(r, t, 1)) {
                    return false;
                }
            }
        }

        bool ParseStorage(wire::Reader& r, PaletteStorage& st, const char** err) {
            auto fail = [&](const char* m) {
                if (err)
                    *err = m;
                return false;
            };
            uint8_t hdr = 0;
            if (!r.ReadByte(hdr))
                return fail("storage header truncated");
            const bool runtimeFlag = (hdr & 1) != 0;
            unsigned bpb = hdr >> 1;
            if (!ValidBits(bpb))
                return fail("invalid bits-per-block");
            st.bitsPerBlock = static_cast<int>(bpb);
            size_t nwords = WordCount(bpb);
            st.words.resize(nwords);
            for (size_t i = 0; i < nwords; i++)
                if (!r.ReadLE32(st.words[i]))
                    return fail("storage words truncated");
            const auto nbtAhead = [&]() {
                if (runtimeFlag)
                    return false;
                wire::Reader peek = r;
                int32_t n = 0;
                uint8_t first = 0;
                if (bpb != 0 && !peek.ReadZigzag32(n))
                    return false;
                return peek.ReadByte(first) && first == 10;
            };
            const bool persistent = nbtAhead();
            st.persistent = persistent;
            const auto readOne = [&](int32_t& value) {
                if (!persistent)
                    return r.ReadZigzag32(value);
                PersistentBlockState block;
                if (!ReadPersistentEntry(r, block) || !gResolver)
                    return false;
                value = gResolver(block);
                return true;
            };
            if (bpb == 0) {
                int32_t v = 0;
                if (!readOne(v))
                    return fail("uniform palette entry truncated");
                st.palette.assign(1, v);
                return true;
            }
            int32_t count = 0;
            if (!r.ReadZigzag32(count) || count <= 0 || count > 4096)
                return fail("bad palette size");
            st.palette.resize(static_cast<size_t>(count));
            for (int32_t i = 0; i < count; i++)
                if (!readOne(st.palette[static_cast<size_t>(i)]))
                    return fail("palette truncated");
            return true;
        }

    }

    void SetPersistentResolver(PersistentResolver resolver) {
        gResolver = resolver;
    }

    namespace {
        constexpr std::array<DimensionRange, 4> kDefaultDimensions{RangeOf(0), RangeOf(1), RangeOf(2),
                                                                   RangeOf(3)};
        auto gDimensions = kDefaultDimensions;
    }

    void ChunkCodec::ResetDimensions() {
        gDimensions = kDefaultDimensions;
    }

    void ChunkCodec::SetDimension(int id, int minY, int heightRange) {
        if (id < 0 || static_cast<size_t>(id) >= gDimensions.size() || heightRange <= 0)
            return;
        gDimensions[static_cast<size_t>(id)] = {minY, heightRange};
    }

    const DimensionRange& ChunkCodec::Dimension(int id) {
        return gDimensions[static_cast<size_t>(id) < gDimensions.size() ? static_cast<size_t>(id) : 0];
    }

    bool ChunkCodec::ParseSubChunk(const uint8_t* data, size_t size, SubChunkData& out, size_t& consumed,
                                   const char** err) {
        auto fail = [&](const char* m) {
            if (err)
                *err = m;
            return false;
        };
        wire::Reader r(data, size);
        uint8_t version = 0;
        if (!r.ReadByte(version))
            return fail("sub-chunk empty");
        out = SubChunkData{};
        out.version = version;
        if (version == 1) {
            PaletteStorage st;
            if (!ParseStorage(r, st, err))
                return false;
            out.storages.push_back(std::move(st));
        } else if (version == 8 || version == 9) {
            uint8_t n = 0;
            if (!r.ReadByte(n) || n > 8)
                return fail("bad storage count");
            if (version == 9) {
                int8_t y = 0;
                if (!r.ReadInt8(y))
                    return fail("y index truncated");
                out.hasYIndex = true;
                out.yIndex = y;
            }
            for (uint8_t i = 0; i < n; i++) {
                PaletteStorage st;
                if (!ParseStorage(r, st, err))
                    return false;
                out.storages.push_back(std::move(st));
            }
        } else {
            return fail("unknown sub-chunk version");
        }
        consumed = size - r.Remaining();
        return true;
    }

    bool ChunkCodec::ExpandIndices(const PaletteStorage& st, CellIndices& out) {
        if (st.palette.empty())
            return false;
        switch (st.bitsPerBlock) {
        case 0:
            out.fill(0);
            return true;
        case 1:
            return ExpandPackedIndices<1>(st, out);
        case 2:
            return ExpandPackedIndices<2>(st, out);
        case 3:
            return ExpandPackedIndices<3>(st, out);
        case 4:
            return ExpandPackedIndices<4>(st, out);
        case 5:
            return ExpandPackedIndices<5>(st, out);
        case 6:
            return ExpandPackedIndices<6>(st, out);
        case 8:
            return ExpandPackedIndices<8>(st, out);
        case 16:
            return ExpandPackedIndices<16>(st, out);
        default:
            return false;
        }
    }

    bool ChunkCodec::ParseBiomeStorage(const uint8_t* data, size_t size, size_t& consumed, BiomeCells& cells,
                                       bool havePrevious) {
        consumed = 0;
        if (!data || size == 0)
            return false;
        if (data[0] == 0xff) {
            if (!havePrevious)
                return false;
            consumed = 1;
            return true;
        }
        // Biome palette values are numeric IDs, not persistent block-state NBT.
        if (!(data[0] & 1))
            return false;
        const auto biomeId = [](int32_t biome) {
            return static_cast<uint8_t>(biome < 0 ? 0 : biome > 255 ? 1 : biome);
        };
        // A zero-bit runtime storage is just its header and one numeric ID.
        if (data[0] == 1) {
            wire::Reader value(data + 1, size - 1);
            int32_t biome = 0;
            if (!value.ReadZigzag32(biome))
                return false;
            cells.fill(biomeId(biome));
            consumed = size - value.Remaining();
            return true;
        }
        wire::Reader reader(data, size);
        PaletteStorage storage;
        if (!ParseStorage(reader, storage, nullptr))
            return false;
        CellIndices indices;
        if (!ExpandIndices(storage, indices))
            return false;
        for (size_t i = 0; i < cells.size(); ++i) {
            cells[i] = biomeId(storage.palette[indices[i]]);
        }
        consumed = size - reader.Remaining();
        return true;
    }

    bool ChunkCodec::Expand(const PaletteStorage& st, CellIds& out) {
        CellIndices idx;
        if (!ExpandIndices(st, idx))
            return false;
        for (int i = 0; i < kCells; i++)
            out[static_cast<size_t>(i)] = st.palette[idx[static_cast<size_t>(i)]];
        return true;
    }

    unsigned ChunkCodec::BitsFor(size_t paletteSize) {
        for (const unsigned bits : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 8u})
            if ((size_t{1} << bits) >= paletteSize)
                return bits;
        return 16;
    }

    namespace {
        template <unsigned Bits> void PackWords(uint8_t* dst, const uint16_t* indices) {
            constexpr unsigned perWord = 32 / Bits;
            const auto word = [&](unsigned count) {
                uint32_t packed = 0;
                for (unsigned k = 0; k < count; k++)
                    packed |= static_cast<uint32_t>(*indices++) << (k * Bits);
                for (int b = 0; b < 4; b++)
                    *dst++ = static_cast<uint8_t>(packed >> (8 * b));
            };
            for (unsigned w = 0; w < kCells / perWord; w++)
                word(perWord);
            if constexpr (kCells % perWord != 0)
                word(kCells % perWord);
        }
    }

    void ChunkCodec::PackIndices(std::vector<uint8_t>& out, const CellIndices& indices, unsigned bits) {
        const size_t at = out.size();
        out.resize(at + WordCount(bits) * 4);
        uint8_t* dst = out.data() + at;
        switch (bits) {
        case 1:
            return PackWords<1>(dst, indices.data());
        case 2:
            return PackWords<2>(dst, indices.data());
        case 3:
            return PackWords<3>(dst, indices.data());
        case 4:
            return PackWords<4>(dst, indices.data());
        case 5:
            return PackWords<5>(dst, indices.data());
        case 6:
            return PackWords<6>(dst, indices.data());
        case 8:
            return PackWords<8>(dst, indices.data());
        case 16:
            return PackWords<16>(dst, indices.data());
        default:
            return;
        }
    }

    namespace {
        ChunkCodec::WireCells OneValue(uint16_t value) {
            // Nobody reads the indices of a palette with one value.
            ChunkCodec::WireCells wire;
            wire.palette.push_back(value);
            return wire;
        }

        ChunkCodec::WireCells IndexPlain(const uint16_t* cells) {
            static thread_local std::vector<int32_t> slotOf(0x10000, -1);
            ChunkCodec::WireCells wire;
            for (int i = 0; i < kCells; i++) {
                const uint16_t value = cells[SwapOrder(i)];
                int32_t& slot = slotOf[value];
                if (slot < 0) {
                    slot = static_cast<int32_t>(wire.palette.size());
                    wire.palette.push_back(value);
                }
                wire.indices[static_cast<size_t>(i)] = static_cast<uint16_t>(slot);
            }
            for (const uint16_t value : wire.palette)
                slotOf[value] = -1;
            return wire;
        }

        // Every byte stands for another value.
        template <class ValueOf> ChunkCodec::WireCells IndexBytes(const uint8_t* cells, ValueOf&& valueOf) {
            ChunkCodec::WireCells wire;
            std::array<int16_t, 256> slotOf;
            slotOf.fill(-1);
            uint16_t* out = wire.indices.data();
            for (int x = 0; x < 16; x++)
                for (int z = 0; z < 16; z++, out += 16) {
                    const uint8_t* column = cells + CellIndex(x, 0, z);
                    int known = 0;
                    for (int y = 0; y < 16; y++) {
                        const int slot = slotOf[column[y << 8]];
                        known |= slot;
                        out[y] = static_cast<uint16_t>(slot);
                    }
                    if (known >= 0)
                        continue;
                    for (int y = 0; y < 16; y++) {
                        const uint8_t cell = column[y << 8];
                        if (slotOf[cell] < 0) {
                            slotOf[cell] = static_cast<int16_t>(wire.palette.size());
                            wire.palette.push_back(valueOf(cell));
                        }
                        out[y] = static_cast<uint16_t>(slotOf[cell]);
                    }
                }
            return wire;
        }

        void WriteUniform(std::vector<uint8_t>& out, int32_t entry) {
            out.push_back(1);
            wire::WriteZigzag32(out, entry);
        }

        template <class Entry>
        void WritePalette(std::vector<uint8_t>& out, const ChunkCodec::CellIndices& indices, size_t size,
                          Entry&& entry) {
            const unsigned bits = ChunkCodec::BitsFor(size);
            out.push_back(static_cast<uint8_t>((bits << 1) | 1));
            ChunkCodec::PackIndices(out, indices, bits);
            if (bits != 0)
                wire::WriteZigzag32(out, static_cast<int32_t>(size));
            for (size_t i = 0; i < size; i++)
                wire::WriteZigzag32(out, entry(i));
        }

    }

    ChunkCodec::WireCells ChunkCodec::ToWire(const Cells16& cells, uint16_t uniform) {
        if (cells.Empty())
            return OneValue(uniform);
        if (const uint16_t* plain = cells.Plain())
            return IndexPlain(plain);
        return IndexBytes(cells.Indices(), [palette = cells.Palette().data()](uint8_t cell) {
            return palette[cell];
        });
    }

    ChunkCodec::WireCells ChunkCodec::BiomesToWire(const ChunkSection& section) {
        if (!section.biomes)
            return OneValue(section.uniformBiome);
        return IndexBytes(section.biomes->data(), [](uint8_t biome) -> uint16_t {
            return biome;
        });
    }

    void ChunkCodec::WriteSubChunk(std::vector<uint8_t>& out, int yIndex, const SectionBlocks& section,
                                   NetworkId networkId) {
        out.push_back(9);
        out.push_back(section.liquid.Empty() ? 1 : 2);
        out.push_back(static_cast<uint8_t>(static_cast<int8_t>(yIndex)));
        const auto layer = [&](const Cells16& cells, uint16_t uniform) {
            if (cells.Empty())
                return WriteUniform(out, networkId(uniform));
            const WireCells wire = ToWire(cells, uniform);
            WritePalette(out, wire.indices, wire.palette.size(), [&](size_t i) {
                return networkId(wire.palette[i]);
            });
        };
        layer(section.blocks, section.uniform);
        if (!section.liquid.Empty())
            layer(section.liquid, 0);
    }

    void ChunkCodec::WriteBiomes(std::vector<uint8_t>& out, const ChunkSection& section) {
        if (!section.biomes)
            return WriteUniform(out, section.uniformBiome);
        const WireCells wire = BiomesToWire(section);
        WritePalette(out, wire.indices, wire.palette.size(), [&](size_t i) {
            return static_cast<int32_t>(wire.palette[i]);
        });
    }

    void ChunkCodec::WriteStorage(std::vector<uint8_t>& out, const CellIds& cells) {
        std::vector<int32_t> palette;
        std::map<int32_t, uint16_t> lookup;
        CellIndices indices;
        for (size_t i = 0; i < cells.size(); i++) {
            const auto [it, added] = lookup.try_emplace(cells[i], static_cast<uint16_t>(palette.size()));
            if (added)
                palette.push_back(cells[i]);
            indices[i] = it->second;
        }
        WritePalette(out, indices, palette.size(), [&](size_t i) {
            return palette[i];
        });
    }

    bool ChunkCodec::ParseColumn(const uint8_t* data, size_t size, uint32_t count, int firstSubY, int slots,
                                 std::vector<std::pair<int, SubChunkData>>& out, size_t& consumed,
                                 const char** err) {
        out.clear();
        consumed = 0;

        if (slots < 0 || (count != 0 && (!data || size == 0))) {
            if (err)
                *err = "inline subchunk count exceeds dimension height";
            return false;
        }
        std::vector<std::pair<int, SubChunkData>> parsed;
        size_t offset = 0;
        int nextY = firstSubY;

        const int loY = std::min(firstSubY, -4);
        const int hiY = std::max(firstSubY + slots, 20);
        uint32_t read = 0;
        while (offset < size && static_cast<int>(parsed.size()) < (hiY - loY)) {

            const uint8_t version = data[offset];
            if (version != 1 && version != 8 && version != 9)
                break;

            const bool counted = read < count;
            if (!counted && version == 1)
                break;
            SubChunkData sc;
            size_t used = 0;
            if (!ParseSubChunk(data + offset, size - offset, sc, used, err)) {
                if (counted)
                    return false;
                break;
            }
            if (!counted && (sc.storages.empty() || (sc.hasYIndex && sc.yIndex != nextY)))
                break;
            ++read;
            int64_t y;
            if (sc.hasYIndex) {
                y = sc.yIndex;
                nextY = static_cast<int>(y) + 1;
            } else {
                y = nextY++;
            }
            offset += used;

            if (y > std::numeric_limits<int>::max() || y < loY || y >= static_cast<int64_t>(hiY))
                continue;
            if (std::ranges::any_of(parsed, [y](const auto& entry) {
                    return entry.first == y;
                }))
                continue;
            parsed.emplace_back(static_cast<int>(y), std::move(sc));
        }
        if (parsed.empty() && count > 0) {
            if (err)
                *err = "inline subchunk count exceeds dimension height";
            return false;
        }
        out = std::move(parsed);
        consumed = offset;
        return true;
    }

}
