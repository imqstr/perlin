#include "world/level/levelgen/feature/RegionView.hpp"

#include "world/level/levelgen/Generator.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace perlin::server::bedrock {
    namespace {
        constexpr int16_t kUnknown = INT16_MIN;

        bool IsGround(const Blocks& blocks, BlockId block) {
            const BlockEntry& entry = blocks.Entry(block);
            return entry.solid && !entry.liquid && !blocks.IsAir(block);
        }
        const ChunkColumn& ColumnAt(ChunkPos center, const ChunkColumn* const* region, int x, int z) {
            return *region[DecorationSlot((x >> 4) - center.x, (z >> 4) - center.z)];
        }
    }

    void SourceBlocks::PlaceIn(ChunkColumn& chunk, int dx, int dz) const {
        const Blocks& catalog = Blocks::Get();
        const uint16_t water = catalog.Id("water");
        for (const auto& [y, x, z, block] : chunks[Slot(dx, dz)]) {
            chunk.Set(x, y, z, Blocks::Runtime(block));
            const uint16_t liquid = (block & kFloodedBit) ? water : BlockRegistry::kAir;
            if (chunk.GetLiquid(x, y, z) != liquid) {
                chunk.SetLiquid(x, y, z, liquid);
            }
        }
    }

    RawSurface::RawSurface(ChunkPos chunk, const ChunkColumn* const* columns)
        : center(chunk), region(columns) {
        heights.fill(kUnknown);
    }

    int RawSurface::At(int x, int z) {
        constexpr int reach = kDecorationReach * 16;
        int16_t& height =
            heights[static_cast<size_t>((z - center.z * 16 + reach) * kSide + (x - center.x * 16 + reach))];
        if (height != kUnknown) {
            return height;
        }
        const Blocks& blocks = Blocks::Get();
        const ChunkColumn& column = ColumnAt(center, region, x, z);
        int y = kMinY + kHeight - 1;
        while (y >= kMinY) {
            const int section = (y - kMinY) >> 4;
            if (const ChunkSection& cells = column.SectionAt(section);
                cells.Uniform() && !IsGround(blocks, cells.uniform)) {
                y = kMinY + section * 16 - 1;
            } else if (IsGround(blocks, column.Get(x & 15, y, z & 15))) {
                break;
            } else {
                --y;
            }
        }
        return height = static_cast<int16_t>(y + 1);
    }

    RegionView::RegionView(ChunkPos centerChunk, ChunkPos sourceChunk, const ChunkColumn* const* columns,
                           RawSurface& surface)
        : center(centerChunk), source(sourceChunk), region(columns), rawSurface(surface),
          bedrock(blocks.Id("minecraft:bedrock")) {
        changedTop.fill(kUnknown);
    }

    const ChunkColumn& RegionView::Raw(int x, int z) const {
        return ColumnAt(center, region, x, z);
    }

    BlockId RegionView::Get(const IVec3& p) const {
        if (!Contains(p)) {
            return p.y < kMinY ? bedrock : kAirId;
        }
        if (p.y < changedTop[Column(p.x, p.z)]) {
            if (const auto it = changed.find(Key(p)); it != changed.end()) {
                return it->second;
            }
        }
        return Raw(p.x, p.z).Get(p.x & 15, p.y, p.z & 15);
    }

    void RegionView::Set(const IVec3& p, BlockId block) {
        if (!Contains(p)) {
            return;
        }
        changed.insert_or_assign(Key(p), block);
        int16_t& top = changedTop[Column(p.x, p.z)];
        top = std::max(top, static_cast<int16_t>(p.y + 1));
        const int dx = (p.x >> 4) - source.x, dz = (p.z >> 4) - source.z;
        if (std::abs(dx) <= 1 && std::abs(dz) <= 1) {
            written.chunks[SourceBlocks::Slot(dx, dz)].push_back({static_cast<int16_t>(p.y),
                                                                  static_cast<uint8_t>(p.x & 15),
                                                                  static_cast<uint8_t>(p.z & 15), block});
        }
    }

    SourceBlocks RegionView::TakeBlocks() {
        for (auto& chunk : written.chunks) {
            chunk.shrink_to_fit();
        }
        return std::move(written);
    }

    int RegionView::Surface(int x, int z) const {
        const int top = changedTop[Column(x, z)], raw = rawSurface.At(x, z);
        if (top == kUnknown) {
            return raw;
        }
        int y = std::max(top, raw) - 1;
        while (y >= kMinY && !IsGround(blocks, Get({x, y, z}))) {
            --y;
        }
        return y + 1;
    }

    BlockKinds::BlockKinds(std::initializer_list<std::string_view> names) {
        for (const std::string_view name : names) {
            kinds.push_back(Blocks::Get().Kind(name));
        }
    }
}
