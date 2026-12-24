#include "client/systems/renderer/chunk/mesh/BlockMesher.hpp"

namespace perlin::mesh_detail {
    float VerticalFaceShade(TerrainLighting lighting, bool up) {
        if (UsesNetherLighting(lighting))
            return BedrockVerticalFaceDimming(Dimension::Nether, up);
        return up ? kShadeTop : kShadeBottom;
    }
    int PickTile(const std::vector<int>& variants, int fallback, uint32_t h) {
        if (variants.empty())
            return fallback;
        return variants[h % variants.size()];
    }

    PackedLight BlendCorner(PackedLight n1, PackedLight n2, PackedLight n3, PackedLight c) {
        if (c.sky > 2 * 16 - 1 || c.block > 2 * 16 - 1) {
            for (PackedLight* n : {&n1, &n2, &n3}) {
                if (n->block == 0 && n->sky == 0)
                    *n = c;
                else if (n->sky == 0)
                    n->sky = c.sky;
            }
        }
        return PackedLight{(n1.block + n2.block + n3.block + c.block) >> 2,
                           (n1.sky + n2.sky + n3.sky + c.sky) >> 2};
    }

    void FaceAxes(const int* normal, int& axis1, int& axis2) {
        axis1 = normal[0] != 0 ? 1 : 0;
        axis2 = normal[2] != 0 ? 1 : 2;
    }

    void FirstCornerOffset(const int* normal, int (&first)[3]) {
        first[0] = first[1] = first[2] = 0;
        if (normal[1] < 0)
            first[0] = -1;
        else if (normal[1] > 0)
            first[0] = 1;
        else if (normal[2] < 0)
            first[1] = 1;
        else if (normal[2] > 0)
            first[0] = -1;
        else if (normal[0] < 0)
            first[1] = 1;
        else
            first[1] = -1;
    }

    PackedLight BlockMesher::LightAt(const int p[3]) const {
        const std::array<int, 2> l = Sample(p[0], p[1], p[2]);
        return PackedLight{l[0] * 16, l[1] * 16};
    }

    static constexpr ptrdiff_t kCellStride[3] = {1, 18 * 18, 18};

    void BlockMesher::ShadeFace(const int center[3], const int normal[3], int axis1, int axis2,
                                const int first[3], float shadeCenter, PackedLight lightCenter,
                                CornerShade out[2][2]) const {
        const int cx = center[0], cy = center[1], cz = center[2];
        const int rx = normal[0] ? 0 : 1, ry = normal[1] ? 0 : 1, rz = normal[2] ? 0 : 1;
        // The nine cells in front of the face are read by index where the cache and the light hold them.
        if (!tFullbright && cx - rx >= -1 && cx + rx <= 16 && cz - rz >= -1 && cz + rz <= 16 &&
            cy - ry >= std::max(cache.yBase, lighting.yBase) &&
            cy + ry < std::min(cache.yBase + cache.yRows, lighting.yBase + lighting.rows)) {
            ShadeFaceInside(center, normal, axis1, axis2, first, shadeCenter, out);
            return;
        }
        struct Tap {
            float ao;
            PackedLight light;
        };
        const auto tap = [&](const int p[3]) {
            return Tap{AoShade(cache, library, p[0], p[1], p[2]), LightAt(p)};
        };
        bool open1[2], open2[2];
        Tap t1[2], t2[2];
        for (int s = 0; s < 2; s++) {
            const int d = s ? 1 : -1;
            int e1[3] = {center[0], center[1], center[2]};
            int e2[3] = {center[0], center[1], center[2]};
            e1[axis1] += d;
            e2[axis2] += d;
            open1[s] = !cache.Occ(e1[0] + normal[0], e1[1] + normal[1], e1[2] + normal[2]);
            open2[s] = !cache.Occ(e2[0] + normal[0], e2[1] + normal[1], e2[2] + normal[2]);
            t1[s] = tap(e1);
            t2[s] = tap(e2);
        }
        bool haveFallback = false;
        Tap fallback{};
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                Tap diagonal;
                if (!open1[a] && !open2[b]) {
                    if (!haveFallback) {
                        const int f[3] = {center[0] + first[0], center[1] + first[1], center[2] + first[2]};
                        fallback = tap(f);
                        haveFallback = true;
                    }
                    diagonal = fallback;
                } else {
                    int corner[3] = {center[0], center[1], center[2]};
                    corner[axis1] += a ? 1 : -1;
                    corner[axis2] += b ? 1 : -1;
                    diagonal = tap(corner);
                }
                const PackedLight blended =
                    BlendCorner(t1[a].light, t2[b].light, diagonal.light, lightCenter);
                out[a][b] = CornerShade{(t1[a].ao + t2[b].ao + diagonal.ao + shadeCenter) * 0.25f,
                                        static_cast<float>(blended.block) / 16.0f,
                                        static_cast<float>(blended.sky) / 16.0f};
            }
    }

    void BlockMesher::ShadeFaceInside(const int center[3], const int normal[3], int axis1, int axis2,
                                      const int first[3], float shadeCenter, CornerShade out[2][2]) const {
        const ptrdiff_t s1 = kCellStride[axis1], s2 = kCellStride[axis2];
        const auto cell = static_cast<ptrdiff_t>(cache.Idx(center[0], center[1], center[2]));
        uint8_t* dimmed = cache.aoCell.data() + cell;
        const uint8_t* light =
            lighting.packed.data() + (cell + (cache.yBase - lighting.yBase) * kCellStride[1]);
        const uint8_t own = light[0];
        unsigned uneven = 0;
        for (const ptrdiff_t a : {-s1, ptrdiff_t{0}, s1})
            for (const ptrdiff_t b : {a - s2, a, a + s2})
                uneven |= dimmed[b] | (light[b] ^ own);
        if (!uneven) {
            out[0][0] = out[0][1] = out[1][0] = out[1][1] =
                CornerShade{1.0f, static_cast<float>(ChunkLighting::Result::Block(own)),
                            static_cast<float>(ChunkLighting::Result::Sky(own))};
            return;
        }

        // By which of the four cells at a corner are dimmed: along both axes, across and in the centre.
        static constexpr auto kOcclusion = [] {
            std::array<float, 16> result{};
            for (int i = 0; i < 16; ++i) {
                const auto shade = [i](int bit) {
                    return i & bit ? 0.2f : 1.0f;
                };
                result[static_cast<size_t>(i)] = (shade(1) + shade(2) + shade(4) + shade(8)) * 0.25f;
            }
            return result;
        }();
        struct Tap {
            unsigned dim, light;
        };
        const bool bright = own >= 0x20 || (own & 15) >= 2;
        // Dark cells take the light of a bright centre. The channels are spread to add four of them at once.
        const auto tap = [&](ptrdiff_t offset) {
            uint8_t& known = dimmed[offset];
            if (known == 0xFF)
                known = AoShadeUncached(cache, library, static_cast<size_t>(cell + offset)) == 1.0f ? 0 : 1;
            unsigned packed = light[offset];
            if (bright && packed < 0x10)
                packed = packed ? packed | (own & 0xF0u) : own;
            return Tap{known, (packed & 0x0F) | (packed & 0xF0) << 4};
        };
        const int behind = axis1 == 0 ? (axis2 == 1 ? 2 : 1) : 0;
        const int past = center[behind] + normal[behind];
        const bool covered =
            behind == 1 ? past >= cache.yBase && past < cache.yBase + cache.yRows : past >= -1 && past <= 16;
        const ptrdiff_t front = cell + normal[behind] * kCellStride[behind];
        const auto open = [&](ptrdiff_t offset) {
            return !covered || !cache.solid[static_cast<size_t>(front + offset)];
        };
        const bool open1[2] = {open(-s1), open(s1)}, open2[2] = {open(-s2), open(s2)};
        const Tap t1[2] = {tap(-s1), tap(s1)}, t2[2] = {tap(-s2), tap(s2)};
        const Tap centre{shadeCenter != 1.0f, (own & 0x0Fu) | (own & 0xF0u) << 4};
        const ptrdiff_t fallback =
            first[0] * kCellStride[0] + first[1] * kCellStride[1] + first[2] * kCellStride[2];
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                const Tap diagonal = tap(!open1[a] && !open2[b] ? fallback : (a ? s1 : -s1) + (b ? s2 : -s2));
                const unsigned sum = t1[a].light + t2[b].light + diagonal.light + centre.light;
                out[a][b] =
                    CornerShade{kOcclusion[t1[a].dim | t2[b].dim << 1 | diagonal.dim << 2 | centre.dim << 3],
                                static_cast<float>(sum & 0xFF) * 0.25f, static_cast<float>(sum >> 8) * 0.25f};
            }
    }

    bool BlockMesher::SameGlass(uint16_t id, uint16_t neighbour, int baseTile) const {
        return neighbour != 0 && (neighbour == id || library->Look(neighbour).side == baseTile);
    }

}
