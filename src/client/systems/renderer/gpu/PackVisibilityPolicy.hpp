#pragma once
#include <cstdint>
#include <array>
#include <optional>
#include <cstddef>
#include <algorithm>
#include <vector>

namespace perlin::gpu {
    // Stock CPU cave/face rejection cannot account for programmable position or
    // lighting. Keep frustum rejection only if the pack requests it, with a
    // margin for displaced vertices at section boundaries.
    inline constexpr float kPackFrustumMargin = 2.0f;
    template<class Frustum>
    Frustum PackTerrainFrustum(Frustum frustum, bool enabled) {
        for (auto& plane : frustum.planes) {
            if (!enabled) {
                for (float& value : plane)
                    value = 0.0f;
            } else {
                plane[3] += kPackFrustumMargin;
            }
        }
        return frustum;
    }

    // Culling can run every frame while selecting exactly the same ranges.
    // Compare the complete pre-sort list, including page relocation and
    // index counts. GPU ring allocations are always rebuilt for the new frame.
    template <class Run>
    bool UpdateShadowRuns(const std::vector<Run>& incoming, std::vector<Run>& previous,
                          std::vector<Run>& runs) {
        if (std::ranges::equal(incoming, previous, [](const Run& a, const Run& b) {
                return a.page == b.page && a.first == b.first && a.count == b.count;
            }))
            return false;
        previous = incoming;
        runs = incoming;
        std::ranges::sort(runs, [](const Run& a, const Run& b) {
            return a.page != b.page ? a.page < b.page : a.first < b.first;
        });
        std::size_t out = 0;
        for (const auto& run : runs) {
            if (out && runs[out - 1].page == run.page &&
                runs[out - 1].first + runs[out - 1].count == run.first)
                runs[out - 1].count += run.count;
            else
                runs[out++] = run;
        }
        runs.resize(out);
        return true;
    }

    // Exact inputs to CPU range selection, independent of shadow-map
    // contents. Programmable terrain does not use camera-dependent culling.
    struct PackShadowSelection {
        uint64_t epoch{};
        bool programmable{}, partial{}, translucent{}, cacheSolid{}, lightCull{}, viewCull{};
        float camX{}, camZ{}, reach{};
        std::array<std::array<double, 4>, 4> lightPlanes{};
        float viewPlanes[6][4]{};
        std::array<float, 6> shifts{};
        bool operator==(const PackShadowSelection&) const = default;
    };

    constexpr bool PackViewShadowCull(bool programmable, bool requested, bool viewValid) {
        return !programmable && requested && viewValid;
    }
}
