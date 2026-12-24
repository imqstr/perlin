#pragma once

namespace perlin {
    class LevelRenderer;
    class RenderContext;
    struct FrameLoop;
}

namespace perlin::worldview {
    // What exists while frames are drawn. It is only valid during the call that receives it.
    struct Stage {
        RenderContext& renderer;
        LevelRenderer& levelRenderer;
        FrameLoop& loop;
    };
}
