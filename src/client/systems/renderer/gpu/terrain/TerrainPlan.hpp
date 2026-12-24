#pragma once

#include "client/systems/renderer/gpu/terrain/TerrainCrossover.hpp"
#include "client/systems/renderer/gpu/terrain/CullWorkPolicy.hpp"

namespace perlin::gpu {
    struct TerrainPaths {
        bool compact;
        bool fixed;

        [[nodiscard]] constexpr TerrainPath preferred() const noexcept {
            if (compact) {
                return TerrainPath::CompactCount;
            }
            return fixed ? TerrainPath::FixedSlots : TerrainPath::Cpu;
        }
    };

    struct TerrainWork {
        std::size_t sections;
        bool forceGpu;
        bool previousCpu;
        bool canTime;
        bool comparable;
        bool shadowCasters;
    };

    struct TerrainPlan {
        TerrainPath preferred;
        bool baselineCpu;
        bool measure;
    };

    [[nodiscard]] constexpr TerrainPlan planTerrain(TerrainPaths paths, TerrainWork work) noexcept {
        const auto preferred = paths.preferred();
        const bool cpu = !work.shadowCasters &&
                         PreferCpuCull(work.sections, CpuTerrainLimit(work.previousCpu), work.forceGpu);
        // Sampling a fallback as the requested GPU path would train the wrong workload.
        const bool measure = preferred != TerrainPath::Cpu && !work.forceGpu && !work.shadowCasters &&
                             work.canTime && work.comparable &&
                             work.sections >= TerrainCrossover::minSections &&
                             work.sections <= TerrainCrossover::maxSections;
        return {preferred, cpu, measure};
    }
}
