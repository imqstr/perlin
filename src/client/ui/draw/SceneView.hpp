#pragma once
#include "client/ui/Scene.hpp"
#include "client/ui/draw/Canvas.hpp"
#include "client/ui/draw/Style.hpp"

#include <array>
#include <climits>
#include <optional>
#include <vector>

namespace perlin::ui::draw {
    struct Hit {
        const SceneNode* node = nullptr;
        int parent = -1;
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        float cx0 = -1e9f, cy0 = -1e9f, cx1 = 1e9f, cy1 = 1e9f;
        bool pointer = true;
    };

    struct Shift {
        std::string id;
        float x = 0, y = 0;
        // How far the pointer can move the box, when it stays inside its parent.
        std::optional<std::array<float, 4>> limits = {};
    };

    struct Rendered {
        std::vector<Batch> batches;
        std::vector<Batch> spare;
        std::vector<Hit> hits;
        float panoSpan = 0;
        std::vector<Shift> shifts;
        bool usesHover = false;
        bool primaryDown = false;
        bool starved = false;
        uint32_t fontStamp = 0;
    };

    float MeasureWrappedTextHeight(const std::vector<SceneRun>& runs, float width);
    void RenderScene(const Scene& scene, const HoverSet& hover, TextureSource& textures, int guiW, int guiH,
                     Rendered& out);
    // The topmost hit under the point, among the ones painted before `below`.
    int HitTest(const Rendered& r, float x, float y, int below = INT_MAX);
    void HoverChain(const Rendered& r, int index, HoverSet& out);
    float PanoOffset(float span, double seconds);
}
