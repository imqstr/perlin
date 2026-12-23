#pragma once
#include "compat.slang"

#define PERLIN_ATLAS_PAGE_LAYERS 2048.0
#ifdef PERLIN_INDEXED_ATLAS
[[vk::binding(96, 1)]] Texture2DArray<float4> perlinAtlasPages[5] : register(t96, space1);
[[vk::binding(1, 1)]] SamplerState s_atlas_s : register(s1, space1);
uint perlinAtlasPageIndex(float page) { return uint(clamp(page, 0.0, 3.0)) + 1u; }
#else
SAMPLER2DARRAY(s_atlas, 0, 1);
SAMPLER2DARRAY(s_atlas2, 86, 87);
SAMPLER2DARRAY(s_atlas3, 88, 89);
SAMPLER2DARRAY(s_atlas4, 90, 91);
#endif

// Devices with fewer than 2048 texture layers keep a square of tiles in every layer.
// Wrap inside the tile here, since the sampler can only wrap the whole layer.
float3 perlinAtlasPlace(float2 uv, float index)
{
    [branch] if (u_atlasGrid.x <= 1.0)
        return float3(uv, index);
    float layer = floor(index / u_atlasGrid.z);
    float cell = index - layer * u_atlasGrid.z;
    float row = floor(cell * u_atlasGrid.y);
    float2 corner = float2(cell - row * u_atlasGrid.x, row);
    // Half a texel from the edge is still the same texel in every nearest-filtered mip.
    float margin = 0.5 * u_textureInfo.x;
    return float3((corner + clamp(frac(uv), margin, 1.0 - margin)) * u_atlasGrid.y, layer);
}

float4 perlinAtlasLod(float3 uvl, float lod)
{

    float tile = floor(uvl.z + 0.5);
    float page = floor(tile * (1.0 / PERLIN_ATLAS_PAGE_LAYERS));
    float3 local = perlinAtlasPlace(uvl.xy, tile - page * PERLIN_ATLAS_PAGE_LAYERS);
#ifdef PERLIN_INDEXED_ATLAS
    return perlinAtlasPages[NonUniformResourceIndex(perlinAtlasPageIndex(page))].SampleLevel(s_atlas_s, local, lod);
#else
    [branch] if (page < 0.5)
        return s_atlas.SampleLevel(s_atlas_s, local, lod);
    [branch] if (page < 1.5)
        return s_atlas2.SampleLevel(s_atlas2_s, local, lod);
    [branch] if (page < 2.5)
        return s_atlas3.SampleLevel(s_atlas3_s, local, lod);
    return s_atlas4.SampleLevel(s_atlas4_s, local, lod);
#endif
}

// Share the first fetch even with single-texel lanes. In that case all
// rotated offsets resolve to the same address in both contributing mips.
// In two-address lanes reconstruct the four terms in their original order.
#define PERLIN_ROTATED_TAPS(tex, samp) { \
    float4 a = tex.SampleLevel(samp, perlinAtlasPlace(uv + float2(0.125, 0.375) * pixelSize, local), lod); \
    [branch] if (tapPattern == 1) return a; \
    float4 b = tex.SampleLevel(samp, perlinAtlasPlace(uv + second * pixelSize, local), lod); \
    [branch] if (tapPattern != 0) { \
        float4 term2 = (tapPattern == 4 || tapPattern == 5) ? a : b; \
        float4 term3 = (tapPattern & 1) != 0 ? b : a; \
        float4 term4 = (tapPattern == 2 || tapPattern == 4 || tapPattern == 7) ? b : a; \
        return (a + term2 + term3 + term4) * 0.25; } \
    float4 c = tex.SampleLevel(samp, perlinAtlasPlace(uv + float2(0.375, -0.125) * pixelSize, local), lod); \
    float4 d = tex.SampleLevel(samp, perlinAtlasPlace(uv + float2(-0.375, 0.125) * pixelSize, local), lod); \
    return (a + b + c + d) * 0.25; }
float4 perlinAtlasRgss(float2 uv, float layer, float pixelSize, float lod, int tapPattern)
{
    float2 second = tapPattern == 4 ? float2(-0.375, 0.125) :
                    tapPattern == 5 ? float2(0.375, -0.125) : float2(-0.125, -0.375);
    float tile = floor(layer + 0.5);
    float page = floor(tile * (1.0 / PERLIN_ATLAS_PAGE_LAYERS));
    float local = tile - page * PERLIN_ATLAS_PAGE_LAYERS;
#ifdef PERLIN_INDEXED_ATLAS
    uint index = perlinAtlasPageIndex(page);
    PERLIN_ROTATED_TAPS(perlinAtlasPages[NonUniformResourceIndex(index)], s_atlas_s)
#else
    [branch] if (page < 0.5) PERLIN_ROTATED_TAPS(s_atlas, s_atlas_s)
    [branch] if (page < 1.5) PERLIN_ROTATED_TAPS(s_atlas2, s_atlas2_s)
    [branch] if (page < 2.5) PERLIN_ROTATED_TAPS(s_atlas3, s_atlas3_s)
    PERLIN_ROTATED_TAPS(s_atlas4, s_atlas4_s)
#endif
}
#undef PERLIN_ROTATED_TAPS

float4 perlinAtlas(float3 uvl)
{

    float scale = u_atlasGrid.x > 1.0 ? u_atlasGrid.y : 1.0;
    float2 gx = ddx(uvl.xy) * scale;
    float2 gy = ddy(uvl.xy) * scale;
    float tile = floor(uvl.z + 0.5);
    float page = floor(tile * (1.0 / PERLIN_ATLAS_PAGE_LAYERS));
    float3 local = perlinAtlasPlace(uvl.xy, tile - page * PERLIN_ATLAS_PAGE_LAYERS);
#ifdef PERLIN_INDEXED_ATLAS
    return perlinAtlasPages[NonUniformResourceIndex(perlinAtlasPageIndex(page))].SampleGrad(s_atlas_s, local, gx, gy);
#else
    if (page < 0.5)
        return s_atlas.SampleGrad(s_atlas_s, local, gx, gy);
    if (page < 1.5)
        return s_atlas2.SampleGrad(s_atlas2_s, local, gx, gy);
    if (page < 2.5)
        return s_atlas3.SampleGrad(s_atlas3_s, local, gx, gy);
    return s_atlas4.SampleGrad(s_atlas4_s, local, gx, gy);
#endif
}
