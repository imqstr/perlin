#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>
#include <conduit/device.hpp>
namespace perlin::gpu {
    // Validity of mip chains. Every base-level write invalidates
    // that texture; ping-pong buffers track independent versions.
    class PackMipValidity {
    public:
        void beginFrame(bool reset) {
            if (reset)
                clear();
        }
        bool valid(conduit::texture_handle h) const { return std::ranges::find(ready, h) != ready.end(); }
        void generated(conduit::texture_handle h) { if (h && !valid(h)) ready.push_back(h); }
        void written(conduit::texture_handle h) { std::erase(ready, h); }
        void clear() { ready.clear(); }
    private:
        std::vector<conduit::texture_handle> ready;
    };
    inline uint32_t PackMipCount(uint32_t w, uint32_t h, bool requested, conduit::format_use support) {
        if (!requested) return 1;
        return conduit::has(support, conduit::format_use::mip_blit) ? std::bit_width(std::max(w, h)) : 0;
    }
}
