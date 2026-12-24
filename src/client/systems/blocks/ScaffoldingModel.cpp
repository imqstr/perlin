#include "client/systems/blocks/ScaffoldingModel.hpp"

#include "client/systems/blocks/BlockLibrary.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace perlin::scaffolding {
    namespace {
        enum Side : uint8_t { Down, Up, North, South, West, East };

        struct Box {
            std::array<float, 3> lo, hi;
        };
        struct Rect {
            float u0, v0, u1, v1;
        };
        // The bars in the order of their quarter turns, each with the side that it faces.
        struct Bar {
            Side outer, inner;
            float x, z, width, depth;
            int turns;
            bool mirrorOuter, mirrorInner;
        };
        constexpr std::array<Bar, 4> kBars{{
            {North, South, 2, 0, 12, 2, 0, false, false},
            {East, West, 14, 2, 2, 12, 1, true, true},
            {West, East, 0, 2, 2, 12, 3, true, false},
            {South, North, 2, 14, 12, 2, 2, false, true},
        }};
        constexpr Rect kUpperEdge{2, 0, 14, 2}, kLowerEdge{2, 14, 14, 16};
        constexpr float kPlateUnderside = 0.996f * 16.0f;

        class Builder {
        public:
            void Legs() {
                for (const float x : {0.0f, 14.0f})
                    for (const float z : {0.0f, 14.0f}) {
                        const Box leg{{x, 0, z}, {x + 2, 16, z + 2}};
                        Face(leg, Up, kTop, {x, z, x + 2, z + 2});
                        Face(leg, Down, kBottom, {x, z, x + 2, z + 2});
                        Face(leg, North, kSide, {14 - x, 0, 16 - x, 16});
                        Face(leg, South, kSide, {x, 0, x + 2, 16});
                        Face(leg, West, kSide, {z, 0, z + 2, 16});
                        Face(leg, East, kSide, {14 - z, 0, 16 - z, 16});
                    }
            }

            void Plate() {
                const Box plate{{2, kPlateUnderside, 2}, {14, 16, 14}};
                Face(plate, Up, kTop, {2, 2, 14, 14});
                Face(plate, Down, kTop, {2, 2, 14, 14}, 1);
            }

            void Bars(bool feet) {
                const float y = feet ? 0.0f : 14.0f;
                const Rect edge = feet ? kLowerEdge : kUpperEdge;
                for (const Bar& bar : kBars) {
                    const Box box{{bar.x, y, bar.z}, {bar.x + bar.width, y + 2, bar.z + bar.depth}};
                    Face(box, bar.outer, kSide, edge, 0, !feet && bar.mirrorOuter);
                    Face(box, bar.inner, kSide, edge, 0, !feet && bar.mirrorInner);
                    Face(box, Down, kBottom, kLowerEdge, bar.turns);
                    if (!feet)
                        Face(box, Up, kTop, {bar.x, bar.z, bar.x + bar.width, bar.z + bar.depth});
                    else
                        Face(box, Up, kBottom, bar.turns % 2 ? kLowerEdge : kUpperEdge, bar.turns);
                }
            }

            std::vector<ModelQuad> Take() {
                return std::move(quads);
            }

        private:
            // The rectangle runs from the top left corner of the face, turned by quarters.
            void Face(const Box& box, Side side, Texture texture, Rect uv, int turns = 0,
                      bool mirrored = false) {
                static constexpr std::array<std::array<std::array<int, 3>, 4>, 6> kCorners{{
                    {{{0, 0, 1}, {0, 0, 0}, {1, 0, 0}, {1, 0, 1}}},
                    {{{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}}},
                    {{{1, 1, 0}, {1, 0, 0}, {0, 0, 0}, {0, 1, 0}}},
                    {{{0, 1, 1}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}}},
                    {{{0, 1, 0}, {0, 0, 0}, {0, 0, 1}, {0, 1, 1}}},
                    {{{1, 1, 1}, {1, 0, 1}, {1, 0, 0}, {1, 1, 0}}},
                }};
                if (mirrored)
                    std::swap(uv.u0, uv.u1);
                const float us[4] = {uv.u0, uv.u0, uv.u1, uv.u1}, vs[4] = {uv.v0, uv.v1, uv.v1, uv.v0};
                ModelQuad& quad = quads.emplace_back(ModelQuad{});
                quad.dir = quad.shadeDir = side;
                quad.tint = -1;
                quad.shade = 1;
                quad.tex = texture;
                const int axis = side < North ? 1 : side < West ? 2 : 0;
                const bool high = side % 2 != 0;
                quad.cull = (high ? box.hi[axis] == 16.0f : box.lo[axis] == 0.0f) ? static_cast<int8_t>(side)
                                                                                  : int8_t{-1};
                for (int i = 0; i < 4; ++i) {
                    for (int k = 0; k < 3; ++k)
                        quad.pos[i][k] = (kCorners[side][i][k] ? box.hi[k] : box.lo[k]) / 16.0f;
                    quad.uv[i][0] = us[(i + turns) % 4];
                    quad.uv[i][1] = vs[(i + turns) % 4];
                }
            }

            std::vector<ModelQuad> quads;
        };

        std::vector<ModelQuad> Build(bool hanging) {
            Builder builder;
            builder.Bars(false);
            if (hanging)
                builder.Bars(true);
            builder.Legs();
            builder.Plate();
            return builder.Take();
        }
    }

    int TileOf(uint16_t texture, const BlockAppearance& look) {
        return texture == kTop ? look.top : texture == kSide ? look.side : look.bottom;
    }

    const std::vector<ModelQuad>& Model(bool hanging) {
        static const std::array<std::vector<ModelQuad>, 2> models{Build(false), Build(true)};
        return models[hanging];
    }

    std::vector<ModelQuad> ItemModel(const BlockAppearance& look) {
        std::vector<ModelQuad> quads = Model(true);
        for (ModelQuad& quad : quads)
            quad.tile = TileOf(quad.tex, look);
        std::erase_if(quads, [](const ModelQuad& quad) {
            return quad.tile <= 0;
        });
        return quads;
    }
}
