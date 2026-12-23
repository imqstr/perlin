#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>
#include <conduit/device.hpp>
namespace perlin::gpu {
    constexpr bool PackDirectSampling(conduit::api api) {
        return api == conduit::api::vulkan || api == conduit::api::d3d12;
    }

    // The built-in reverse-depth shader uses point sampling across the full image.
    constexpr bool PackBaseDepthCopy(conduit::api api, uint32_t width, uint32_t height, uint32_t outWidth,
                                     uint32_t outHeight) {
        return PackDirectSampling(api) && width && height && outWidth >= width && outHeight >= height;
    }

    // Native destruction is fence-deferred. Budget for another whole working
    // set, scaled up with the target area, before allowing allocations to overlap.
    constexpr bool CanOverlapPackResize(const conduit::memory_budget& memory, uint64_t oldPixels,
                                        uint64_t newPixels) {
        if (!memory.valid || !memory.device_usage || memory.device_usage >= memory.device_budget ||
            !oldPixels || !newPixels)
            return false;
        const auto spare = memory.device_budget - memory.device_usage;
        const auto growth = std::max(1.0, static_cast<double>(newPixels) / static_cast<double>(oldPixels));
        return static_cast<double>(memory.device_usage) * growth < static_cast<double>(spare);
    }

    constexpr bool PackImageTargetClear(conduit::api api, conduit::texture_dim dim,
                                        conduit::format_use support, bool everyFrame) {
        return everyFrame && PackDirectSampling(api) && dim == conduit::texture_dim::tex2d &&
               conduit::has(support, conduit::format_use::color_target);
    }

    constexpr bool NativePackBufferFill(conduit::api api, uint64_t bytes) {
        return api == conduit::api::vulkan && bytes && bytes % sizeof(uint32_t) == 0;
    }

    // Earlier Conduit headers only expose the copy-destination contract.
    template <class Gpu, class List>
    bool BuildSampledMips(Gpu& gpu, List& list, conduit::texture_handle texture) {
        using conduit::state;
        if constexpr (requires { list.generate_sampled_mips(texture, state::copy_dst); }) {
            if (PackDirectSampling(gpu.Api()) && list.generate_sampled_mips(texture, gpu.StateOf(texture))) {
                gpu.SetState(texture, state::shader_read);
                return true;
            }
        }
        gpu.Transition(list, texture, state::copy_dst);
        if (!list.generate_mips(texture))
            return false;
        gpu.Transition(list, texture, state::shader_read);
        return true;
    }

    // Validity of mip chains. Every base-level write invalidates
    // that texture; ping-pong buffers track independent versions.
    class PackMipValidity {
    public:
        void beginFrame(bool reset) {
            if (reset)
                clear();
        }
        bool valid(conduit::texture_handle h) const {
            return std::ranges::find(ready, h) != ready.end();
        }
        void generated(conduit::texture_handle h) {
            if (h && !valid(h))
                ready.push_back(h);
        }
        void written(conduit::texture_handle h) {
            std::erase(ready, h);
        }
        void clear() {
            ready.clear();
        }

    private:
        std::vector<conduit::texture_handle> ready;
    };
    inline uint32_t PackMipCount(uint32_t w, uint32_t h, bool requested, conduit::format_use support) {
        if (!requested)
            return 1;
        return conduit::has(support, conduit::format_use::mip_blit) ? std::bit_width(std::max(w, h)) : 0;
    }
}
