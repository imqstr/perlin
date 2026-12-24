#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>

namespace perlin::gpu {
    // Fragment locations are positional; never compact the available buffers or
    // silently substitute colortex0 for an absent target.
    template <class Handle, class Resolve>
    bool ResolvePackAttachments(const std::vector<int>& indices, size_t count, size_t limit, Resolve resolve,
                                std::vector<Handle>& out) {
        out.clear();
        if (indices.size() > limit)
            return false;
        out.reserve(indices.size());
        for (int index : indices) {
            if (index < 0 || static_cast<size_t>(index) >= count) {
                out.clear();
                return false;
            }
            const Handle target = resolve(index);
            if (!target || std::ranges::find(out, target) != out.end()) {
                out.clear();
                return false;
            }
            out.push_back(target);
        }
        return true;
    }
}
