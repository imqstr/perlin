#pragma once

#include "render/UiPrimitives.hpp"
#include <algorithm>
#include <cmath>

namespace perlin::gpu {
    inline void ScalarSphere(const UiVertex* v, uint32_t n, float out[4]) {
        if (!n) {
            out[0] = out[1] = out[2] = 0;
            out[3] = -1;
            return;
        }
        float lo[3] = {v[0].x, v[0].y, v[0].z}, hi[3] = {v[0].x, v[0].y, v[0].z};
        for (uint32_t i = 1; i < n; i++) {
            const float p[3] = {v[i].x, v[i].y, v[i].z};
            for (int k = 0; k < 3; k++) {
                lo[k] = std::min(lo[k], p[k]);
                hi[k] = std::max(hi[k], p[k]);
            }
        }
        float r2 = 0;
        for (int k = 0; k < 3; k++)
            out[k] = (lo[k] + hi[k]) * 0.5f;
        for (uint32_t i = 0; i < n; i++) {
            const float dx = v[i].x - out[0], dy = v[i].y - out[1], dz = v[i].z - out[2];
            r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
        }
        out[3] = std::sqrt(r2);
    }

    // Four independent reductions let the compiler process a quad in parallel.
    // Keep the original distance expression and use the exact farthest vertex.
    inline void UiSphere(const UiVertex* v, uint32_t n, float out[4]) {
        if (n < 16 || n % 4 != 0) {
            ScalarSphere(v, n, out);
            return;
        }
        float lx[4], ly[4], lz[4], hx[4], hy[4], hz[4];
        for (unsigned j = 0; j < 4; ++j) {
            lx[j] = hx[j] = v[0].x;
            ly[j] = hy[j] = v[0].y;
            lz[j] = hz[j] = v[0].z;
        }
        for (uint32_t i = 0; i < n; i += 4) {
            for (unsigned j = 0; j < 4; ++j) {
                const auto& p = v[i + j];
                lx[j] = std::min(lx[j], p.x);
                ly[j] = std::min(ly[j], p.y);
                lz[j] = std::min(lz[j], p.z);
                hx[j] = std::max(hx[j], p.x);
                hy[j] = std::max(hy[j], p.y);
                hz[j] = std::max(hz[j], p.z);
            }
        }
        const auto center = [](const float* l, const float* h) {
            return (*std::min_element(l, l + 4) + *std::max_element(h, h + 4)) * 0.5f;
        };
        out[0] = center(lx, hx);
        out[1] = center(ly, hy);
        out[2] = center(lz, hz);
        float radii[4] = {};
        for (uint32_t i = 0; i < n; i += 4) {
            for (unsigned j = 0; j < 4; ++j) {
                const auto& p = v[i + j];
                const float dx = p.x - out[0], dy = p.y - out[1], dz = p.z - out[2];
                radii[j] = std::max(radii[j], dx * dx + dy * dy + dz * dz);
            }
        }
        out[3] = std::sqrt(*std::max_element(radii, radii + 4));
    }
}
