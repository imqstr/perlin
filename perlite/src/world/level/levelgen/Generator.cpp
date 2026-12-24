#include "world/level/levelgen/Generator.hpp"

#include "util/Log.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace perlin::server {

    FlatCpuBackend::FlatCpuBackend(const ServerConfig& config) {
        std::vector<uint16_t> profile(static_cast<size_t>(kHeight), BlockRegistry::kAir);
        size_t top = 0;
        for (const FlatLayer& layer : config.flatLayers) {
            const uint16_t id = BlockCatalog::Instance().DefaultBlock(layer.block);
            for (int i = 0; i < layer.count && top < profile.size(); i++)
                profile[top++] = id;
        }
        std::array<uint16_t, kCells> cells;
        for (int section = 0; section < kSections; section++) {
            for (int cell = 0; cell < kCells; cell++)
                cells[static_cast<size_t>(cell)] = profile[static_cast<size_t>(section * 16 + (cell >> 8))];
            column.SetSection(section, cells.data());
        }
        column.Pack();
    }

    void FlatCpuBackend::Generate(std::span<const ChunkPos> positions, std::span<ChunkColumn> out) {
        std::fill_n(out.begin(), std::min(positions.size(), out.size()), column);
    }

    int FlatSurfaceY(const ServerConfig& config) {
        int total = 0;
        for (const FlatLayer& l : config.flatLayers)
            total += l.count;
        return kMinY + total;
    }
}
