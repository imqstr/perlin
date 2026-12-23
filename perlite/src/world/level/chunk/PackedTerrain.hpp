#pragma once
#include "world/level/chunk/Chunk.hpp"
#include <bitset>

namespace perlin::server {
    class PackedTerrain {
        ChunkColumn base;
        std::bitset<3 * kSections> packed;
        std::vector<uint16_t> runs;
        size_t bytes = 0;

        template <class T> void Pack(std::unique_ptr<std::array<T, kCells>>& cells, size_t slot) {
            if (!cells)
                return;
            const size_t start = runs.size();
            const auto& data = *cells;
            for (size_t i = 0; i < data.size();) {
                const T value = data[i];
                const size_t first = i++;
                while (i < data.size() && data[i] == value)
                    ++i;
                runs.push_back(static_cast<uint16_t>(i - first));
                runs.push_back(value);
                if ((runs.size() - start) * sizeof(uint16_t) >= sizeof(data)) {
                    runs.resize(start);
                    bytes += sizeof(data);
                    return;
                }
            }
            packed.set(slot);
            cells.reset();
        }

        template <class T>
        void Restore(std::unique_ptr<std::array<T, kCells>>& cells, size_t slot, size_t& cursor) const {
            if (!packed.test(slot))
                return;
            cells = std::make_unique_for_overwrite<std::array<T, kCells>>();
            for (size_t i = 0; i < kCells;) {
                const auto count = runs[cursor++];
                const auto value = static_cast<T>(runs[cursor++]);
                std::fill_n(cells->data() + i, count, value);
                i += count;
            }
        }

    public:
        explicit PackedTerrain(const ChunkColumn& column) : base(column.Clone()) {
            base.generatedNow = column.generatedNow;
            for (size_t i = 0; i < kSections; ++i) {
                Pack(base.sections[i].cells, i);
                Pack(base.liquids[i], i + kSections);
                Pack(base.blockBiomes[i].cells, i + 2 * kSections);
            }
            runs.shrink_to_fit();
            bytes += sizeof(*this) + runs.capacity() * sizeof(uint16_t) +
                     base.generated.capacity() * sizeof(GeneratedExtra);
            for (const auto& extra : base.generated)
                bytes += extra.text.capacity();
        }

        size_t Bytes() const {
            return bytes;
        }

        ChunkColumn Unpack() const {
            auto out = base.Clone();
            out.generatedNow = base.generatedNow;
            size_t cursor = 0;
            for (size_t i = 0; i < kSections; ++i) {
                Restore(out.sections[i].cells, i, cursor);
                Restore(out.liquids[i], i + kSections, cursor);
                Restore(out.blockBiomes[i].cells, i + 2 * kSections, cursor);
            }
            return out;
        }
    };
}
