#pragma once

namespace perlin::entity {
    struct ShulkerShell {
        int peekTarget = 0; // percent
        int attachFace = 0;
        float peek = 0.0f, prevPeek = 0.0f;
    };
}
