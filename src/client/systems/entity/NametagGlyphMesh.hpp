#pragma once
#include <vector>

namespace perlin::entity {
    // Store shadow quads first so one shared quad index buffer preserves blend order.
    template <class Vertex>
    inline void FinishNametagGlyphs(std::vector<Vertex>& shadows, const std::vector<Vertex>& foreground) {
        shadows.insert(shadows.end(), foreground.begin(), foreground.end());
    }
}
