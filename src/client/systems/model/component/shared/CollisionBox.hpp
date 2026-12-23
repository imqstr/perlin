#pragma once

namespace perlin::entity {
    // Metadata may update one dimension independently. Negative means absent.
    struct CollisionBox {
        float boxWidth = -1.0f, boxHeight = -1.0f;
    };
}
