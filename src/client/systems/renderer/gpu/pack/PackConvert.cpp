#include "client/systems/renderer/gpu/pack/PackConvert.hpp"
#include "client/systems/renderer/gpu/pack/PackTerrainColor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace perlin::gpu {
    namespace {
        // Local mesh conversion only needs these small scalar vector operations.
        // Keep this hot path independent of any graphics/math SDK.
        struct Vec3 {
            float x, y, z;
            explicit Vec3(float all) : x(all), y(all), z(all) {}
            Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
            Vec3 operator+(Vec3 b) const {
                return {x + b.x, y + b.y, z + b.z};
            }
            Vec3 operator-(Vec3 b) const {
                return {x - b.x, y - b.y, z - b.z};
            }
            Vec3 operator-() const {
                return {-x, -y, -z};
            }
            Vec3 operator*(float f) const {
                return {x * f, y * f, z * f};
            }
            Vec3 operator/(float f) const {
                return {x / f, y / f, z / f};
            }
        };
        struct Vec2 {
            float x, y;
            Vec2 operator-(Vec2 b) const {
                return {x - b.x, y - b.y};
            }
        };
        float Dot(Vec3 a, Vec3 b) {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }
        Vec3 Cross(Vec3 a, Vec3 b) {
            return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        }
        float Length(Vec3 v) {
            return std::sqrt(Dot(v, v));
        }
        Vec3 Floor(Vec3 v) {
            return {std::floor(v.x), std::floor(v.y), std::floor(v.z)};
        }

        struct QuadBasis {
            Vec3 normal;
            Vec3 tangent;
            float handedness;
            Vec3 blockCentre;
        };

        struct QuadClass {
            int packId = -1;
            bool fluid = false;
            float emission = 0.0f;
            bool translucent = false;
            uint16_t block = 0;
        };

        struct PackedQuad {
            uint16_t normal[4];
            uint16_t tangent[4];
            float entity[2];
            uint16_t emission;
        };

        struct AtlasCoords {
            float u[4];
            float v[4];
            float mid[2];
        };

        bool IsTranslucentLayer(uint8_t layer) {
            return layer == static_cast<uint8_t>(RenderLayer::Translucent) ||
                   layer == static_cast<uint8_t>(RenderLayer::TranslucentCull);
        }

        Vec3 PositionOf(const Vertex& v) {
            return {v.x, v.y, v.z};
        }

        Vec3 RawNormal(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, bool& validFirst) {
            Vec3 n = Cross(p1 - p0, p2 - p0);
            validFirst = Dot(n, n) >= 1e-12f;
            if (!validFirst)
                n = Cross(p2 - p0, p3 - p0);
            const float len = Length(n);
            return len > 1e-8f ? -n / len : Vec3(0, 1, 0);
        }

        Vec3 QuadTangent(const Vertex* v, const Vec3& p0, const Vec3& p1, const Vec3& p2, bool validFirst,
                         float& handedness) {
            const Vec2 uv0(v[0].u, v[0].v), uv1(v[1].u, v[1].v), uv2(v[2].u, v[2].v);
            const Vec3 e1 = p1 - p0, e2 = p2 - p0;
            const Vec2 d1 = uv1 - uv0, d2 = uv2 - uv0;
            const float det = d1.x * d2.y - d2.x * d1.y;
            Vec3 tangent = std::fabs(det) > 1e-8f ? (e1 * d2.y - e2 * d1.y) / det : e1;
            if (Dot(tangent, tangent) < 1e-12f)
                tangent = Vec3(1, 0, 0);
            tangent = tangent * (1.0f / Length(tangent));
            // Clockwise faces use -cross(e1, e2), so the UV determinant gives
            // the opposite sign. A collapsed first triangle has no orientation.
            handedness = validFirst && det > 1e-8f ? -1.0f : 1.0f;
            return tangent;
        }

        QuadBasis ComputeBasis(const Vertex* v, const QuadInfo* info) {
            const Vec3 p0 = PositionOf(v[0]), p1 = PositionOf(v[1]), p2 = PositionOf(v[2]),
                       p3 = PositionOf(v[3]);
            bool validFirst;
            const Vec3 n = RawNormal(p0, p1, p2, p3, validFirst);
            const Vec3 centre = (p0 + p1 + p2 + p3) * 0.25f;
            const Vec3 blockOrigin = info ? Vec3(info->bx, info->by, info->bz) : Floor(centre - n * 0.01f);
            const Vec3 blockCentre = blockOrigin + Vec3(0.5f);
            // Tessellator uses clockwise front faces. The block centre is not a
            // valid normal reference for thin/inset or crossed model geometry.
            float handedness = 1.0f;
            const Vec3 tangent = QuadTangent(v, p0, p1, p2, validFirst, handedness);
            return {n, tangent, handedness, blockCentre};
        }

        QuadClass Classify(const Vertex* v, const QuadInfo* info, const PackConvertContext& ctx) {
            QuadClass c;
            if (info) {
                c.block = info->block;
                c.translucent = IsTranslucentLayer(info->layer);
            }
            const uint16_t block = c.block;
            const int tile = static_cast<int>(v[0].light >> 16);
            const bool water = tile >= 0 && (tile == ctx.fluidTiles[0] || tile == ctx.fluidTiles[1]);
            const bool lava = tile >= 0 && (tile == ctx.fluidTiles[2] || tile == ctx.fluidTiles[3]);
            if (water || lava) {
                c.fluid = true;
                c.packId = ctx.fluidIds[water ? 0 : 1];
            } else if (block && ctx.resolveBlock) {
                const auto properties = ctx.resolveBlock(block);
                c.packId = properties.id;
                c.fluid = properties.fluid;
            } else if (block) {
                if (ctx.packBlockId)
                    c.packId = ctx.packBlockId(block);
                if (ctx.isFluid)
                    c.fluid = ctx.isFluid(block);
            }
            if (block && ctx.blockEmission)
                c.emission = static_cast<float>(std::clamp(ctx.blockEmission(block), 0, 15));
            return c;
        }

        AtlasCoords AtlasCoordsOf(const Vertex* v, const PackConvertContext& ctx) {
            const float inset = 1.0f / (2.0f * static_cast<float>(ctx.atlasTilePx));
            const float span = 1.0f - 2.0f * inset;
            const float invCols = 1.0f / static_cast<float>(ctx.gridCols),
                        invRows = 1.0f / static_cast<float>(ctx.gridRows);
            AtlasCoords a;
            for (int i = 0; i < 4; i++) {
                const uint32_t tile = v[i].light >> 16;
                const int gx = static_cast<int>(tile % static_cast<uint32_t>(ctx.gridCols)),
                          gy = static_cast<int>(tile / static_cast<uint32_t>(ctx.gridCols));
                a.u[i] = (static_cast<float>(gx) + inset + v[i].u * span) * invCols;
                a.v[i] = (static_cast<float>(gy) + inset + v[i].v * span) * invRows;
            }
            a.mid[0] = (a.u[0] + a.u[1] + a.u[2] + a.u[3]) * 0.25f;
            a.mid[1] = (a.v[0] + a.v[1] + a.v[2] + a.v[3]) * 0.25f;
            return a;
        }

        void Put(uint8_t* base, uint32_t offset, const void* data, size_t bytes) {
            std::memcpy(base + offset, data, bytes);
        }

        template <bool Compact>
        void WriteVertex(uint8_t* o, const Vertex& v, int corner, const QuadBasis& basis,
                         const PackedQuad& packed, const AtlasCoords& atlas, const PackConvertContext& ctx) {
            const float pos[3] = {v.x, v.y, v.z};
            const uint32_t abgr =
                PackTerrainColor(v.rgba, v.normal, v.tangent, ctx.oldLighting, ctx.separateAo);
            const float uv[2] = {atlas.u[corner], atlas.v[corner]};
            const float light[2] = {static_cast<float>(v.light & 0xFF),
                                    ctx.noSkyLight ? 0.0f : static_cast<float>((v.light >> 8) & 0xFF)};
            const Vec3 toMid = (basis.blockCentre - Vec3(pos[0], pos[1], pos[2])) * 64.0f;
            const uint16_t midBlock[4] = {ToHalf(std::clamp(std::round(toMid.x), -127.0f, 127.0f)),
                                          ToHalf(std::clamp(std::round(toMid.y), -127.0f, 127.0f)),
                                          ToHalf(std::clamp(std::round(toMid.z), -127.0f, 127.0f)),
                                          packed.emission};
            Put(o, kPos, pos, 12);
            Put(o, kColor, &abgr, 4);
            Put(o, kUv, uv, 8);
            if constexpr (Compact) {
                static constexpr auto half = [] {
                    std::array<uint16_t, 256> table{};
                    for (size_t i = 0; i < table.size(); ++i)
                        table[i] = ToHalf(static_cast<float>(i));
                    return table;
                }();
                const uint16_t pair[2] = {half[v.light & 255],
                                          half[ctx.noSkyLight ? 0 : (v.light >> 8) & 255]};
                Put(o, kLight, pair, 4);
            } else {
                Put(o, kLight, light, 8);
            }
            Put(o, PackOffsetFor(kNormal, Compact), packed.normal, 8);
            Put(o, PackOffsetFor(kEntity, Compact), packed.entity, 8);
            Put(o, PackOffsetFor(kMid, Compact), atlas.mid, 8);
            Put(o, PackOffsetFor(kMidBlock, Compact), midBlock, 8);
            Put(o, PackOffsetFor(kTangent, Compact), packed.tangent, 8);
        }
    }

    template <bool Compact>
    static void ConvertTerrain(const std::vector<Vertex>& verts, const std::vector<QuadInfo>& quads,
                               const PackConvertContext& ctx, std::vector<uint8_t>& out) {
        const bool haveQuads = quads.size() * 4 == verts.size();
        constexpr size_t stride = Compact ? kCompactPackBytes : kPackVertexBytes;
        out.resize(verts.size() * stride);
        // Every complete vertex is written in full. Preserve zero padding on
        // incomplete input even when the fallback buffer is reused.
        if (verts.size() % 4)
            std::fill(out.end() - (verts.size() % 4) * stride, out.end(), uint8_t{});
        QuadClass previous{};
        uint32_t lastTile = ~0u;
        uint8_t lastLayer = 0;
        for (size_t q = 0; q + 3 < verts.size(); q += 4) {
            const Vertex* v = &verts[q];
            const QuadInfo* info = haveQuads ? &quads[q / 4] : nullptr;
            const QuadBasis basis = ComputeBasis(v, info);
            const uint32_t tile = v->light >> 16;
            if (tile != lastTile || (info && (info->block != previous.block || info->layer != lastLayer))) {
                previous = Classify(v, info, ctx);
                lastTile = tile;
                lastLayer = info ? info->layer : 0;
            }
            QuadClass cls = previous;
            const AtlasCoords atlas = AtlasCoordsOf(v, ctx);
            if (cls.translucent && ctx.traceTranslucent)
                ctx.traceTranslucent(cls.block, cls.packId, v[0].rgba);
            if (ctx.dropBlockIds)
                cls.packId = -1;
            const PackedQuad packed{
                {ToHalf(basis.normal.x), ToHalf(basis.normal.y), ToHalf(basis.normal.z), 0},
                {ToHalf(basis.tangent.x), ToHalf(basis.tangent.y), ToHalf(basis.tangent.z),
                 ToHalf(basis.handedness)},
                {static_cast<float>(cls.packId), cls.fluid ? 1.0f : 0.0f},
                ToHalf(cls.emission)};
            for (int i = 0; i < 4; i++)
                WriteVertex<Compact>(out.data() + (q + static_cast<size_t>(i)) * stride, v[i], i, basis,
                                     packed, atlas, ctx);
        }
    }

    void ConvertQuads(const std::vector<Vertex>& verts, const std::vector<QuadInfo>& quads,
                      const PackConvertContext& ctx, std::vector<uint8_t>& out) {
        if (ctx.compactLight)
            ConvertTerrain<true>(verts, quads, ctx, out);
        else
            ConvertTerrain<false>(verts, quads, ctx, out);
    }
}
