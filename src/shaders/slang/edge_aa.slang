#pragma once
// Edge-directed spatial AA. The selected quality limits the endpoint search
// on each side of an edge. No multisample render target or history is required.
float perlinAALuma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
float perlinAALumaAt(float2 uv) { return perlinAALuma(texture2DLod(s_cur, uv, 0.0).rgb); }

// minContrast/relativeContrast skip low-contrast detail; subpixelStrength scales
// the single-pixel-feature blend. perlinEdgeAA keeps the original tuning.
float3 perlinEdgeAATuned(float2 uv, float2 texel, float3 center, float quality, float minContrast,
                         float relativeContrast, float subpixelStrength)
{
    [branch] if (quality < 0.5) return center;
    float m = perlinAALuma(center);
    float n = perlinAALumaAt(uv - float2(0.0, texel.y));
    float s = perlinAALumaAt(uv + float2(0.0, texel.y));
    float w = perlinAALumaAt(uv - float2(texel.x, 0.0));
    float e = perlinAALumaAt(uv + float2(texel.x, 0.0));
    float lo = min(m, min(min(n, s), min(w, e)));
    float hi = max(m, max(max(n, s), max(w, e)));
    float contrast = hi - lo;
    // Do not filter flat or low-contrast texture detail.
    [branch] if (contrast < max(minContrast, hi * relativeContrast)) return center;

    float nw = perlinAALumaAt(uv + texel * float2(-1.0, -1.0));
    float ne = perlinAALumaAt(uv + texel * float2(1.0, -1.0));
    float sw = perlinAALumaAt(uv + texel * float2(-1.0, 1.0));
    float se = perlinAALumaAt(uv + texel * float2(1.0, 1.0));
    float horizontal = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e);
    float vertical = abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * m) + abs(sw + se - 2.0 * s);
    bool alongX = horizontal >= vertical;
    float sideA = alongX ? n : w;
    float sideB = alongX ? s : e;
    float gradientA = abs(sideA - m);
    float gradientB = abs(sideB - m);
    bool towardA = gradientA >= gradientB;
    float gradient = max(gradientA, gradientB);
    [branch] if (gradient < 1.0e-5) return center;

    float2 normal = alongX ? float2(0.0, texel.y) : float2(texel.x, 0.0);
    if (towardA) normal = -normal;
    float2 tangent = alongX ? float2(texel.x, 0.0) : float2(0.0, texel.y);
    float2 edge = uv + 0.5 * normal;
    float edgeLuma = 0.5 * (m + (towardA ? sideA : sideB));
    float threshold = gradient * 0.25;
    int steps = int(clamp(quality, 1.0, 16.0));
    // A small, bounded subpixel component catches single-pixel geometry while
    // avoiding the wide texture-smearing taps of the old filter.
    float average = (2.0 * (n + s + w + e) + nw + ne + sw + se) / 12.0;
    float subpixel = saturate(abs(average - m) / max(contrast, 1.0e-5));
    subpixel = subpixel * subpixel * (3.0 - 2.0 * subpixel);
    subpixel = subpixel * subpixel * subpixelStrength;

    // At distance i the largest remaining coverage is 0.5 - i/(i + steps).
    // Stop once even that endpoint cannot change the final subpixel offset.
    // Keep near ties in the search to cover floating-point rounding.
    float searchLimit = (0.5 - subpixel) * float(steps) + 1.0e-5;
    float searchSlope = 0.5 + subpixel;
    // Both searches end at steps even if their last sample misses. Equal
    // distances have zero coverage, so the final samples cannot affect it.
    float coverage = 0.0;
    [loop] for (int i = 1; i < steps; ++i)
    {
        if (float(i) * searchSlope > searchLimit) break;
        float left = perlinAALumaAt(edge - tangent * float(i)) - edgeLuma;
        float right = perlinAALumaAt(edge + tangent * float(i)) - edgeLuma;
        bool hitLeft = abs(left) >= threshold;
        bool hitRight = abs(right) >= threshold;
        if (!hitLeft && !hitRight) continue;
        if (hitLeft && hitRight) break;

        // The nearer endpoint is fixed. Only an opposite-side endpoint
        // can contribute, and only the distance on the far side matters.
        float delta = hitLeft ? left : right;
        if ((delta < 0.0) == (m < edgeLuma)) break;
        float2 farStep = hitLeft ? tangent : -tangent;
        int farDistance = steps;
        [loop] for (int j = i + 1; j < steps; ++j)
        {
            if (abs(perlinAALumaAt(edge + farStep * float(j)) - edgeLuma) >= threshold)
            {
                farDistance = j;
                break;
            }
        }
        coverage = max(0.0, 0.5 - float(i) / float(i + farDistance));
        break;
    }

    float offset = max(coverage, subpixel);
    [branch] if (offset < 1.0e-4) return center;
    return texture2DLod(s_cur, uv + normal * min(offset, 0.5), 0.0).rgb;
}

float3 perlinEdgeAA(float2 uv, float2 texel, float3 center, float quality)
{
    return perlinEdgeAATuned(uv, texel, center, quality, 0.025, 0.10, 0.35);
}
