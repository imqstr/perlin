#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace perlin {
    // Return true only when the visible RGBA payload changes. Keep flipbook
    // interpolation, rounding and the nearly transparent sample rule exact.
    inline bool UpdateAnimationFrame(uint8_t* dst, const uint8_t* current, const uint8_t* next, size_t bytes,
                                     uint64_t ticks, uint64_t subframe) {
        if (subframe == 0 || current == next) {
            if (std::memcmp(dst, current, bytes) == 0)
                return false;
            std::memcpy(dst, current, bytes);
            return true;
        }
        // For 8-bit channels truncating the weight costs less than 255 units
        // in Q24. Bias ties upward. The closest non-tie lies at least
        // 2^24 / (2 * ticks) >= 512 units away, beyond the combined error.
        constexpr uint32_t one = 1u << 24;
        const bool fixed = ticks <= 16384;
        const uint32_t weight = fixed ? static_cast<uint32_t>(subframe * one / ticks) : 0;
        bool changed = false;
        size_t i = 0;
#if defined(__ARM_NEON)
        if (fixed && bytes >= 32) {
            uint8x8_t differences = vdup_n_u8(0);
            const auto blend = [&](uint16x4_t a, uint16x4_t b) {
                auto sum = vmlaq_n_u32(vdupq_n_u32(one / 2 + 255), vmovl_u16(a), one - weight);
                return vshrn_n_u32(vmlaq_n_u32(sum, vmovl_u16(b), weight), 16);
            };
            for (; i + 32 <= bytes; i += 32) {
                const auto a = vld4_u8(current + i);
                const auto b = vld4_u8(next + i);
                const auto old = vld4_u8(dst + i);
                const auto skipA = vcle_u8(a.val[3], vdup_n_u8(2));
                const auto skipB = vcle_u8(b.val[3], vdup_n_u8(2));
                uint8x8x4_t out;
                for (int c = 0; c < 4; ++c) {
                    const auto x = vmovl_u8(a.val[c]), y = vmovl_u8(b.val[c]);
                    const auto low = blend(vget_low_u16(x), vget_low_u16(y));
                    const auto high = blend(vget_high_u16(x), vget_high_u16(y));
                    const auto mixed = vshrn_n_u16(vcombine_u16(low, high), 8);
                    out.val[c] = vbsl_u8(skipA, b.val[c], vbsl_u8(skipB, a.val[c], mixed));
                    differences = vorr_u8(differences, veor_u8(old.val[c], out.val[c]));
                }
                vst4_u8(dst + i, out);
            }
            changed = vget_lane_u64(vreinterpret_u64_u8(differences), 0) != 0;
        }
#endif
        for (; i < bytes; i += 4) {
            if (current[i + 3] <= 2 || next[i + 3] <= 2) {
                const auto* sample = (current[i + 3] <= 2 ? next : current) + i;
                if (std::memcmp(dst + i, sample, 4) != 0) {
                    std::memcpy(dst + i, sample, 4);
                    changed = true;
                }
                continue;
            }
            for (size_t c = i; c < i + 4; ++c) {
                const auto value = static_cast<uint8_t>(
                    fixed ? (current[c] * (one - weight) + next[c] * weight + one / 2 + 255) >> 24
                          : (current[c] * (ticks - subframe) + next[c] * subframe + ticks / 2) / ticks);
                changed |= dst[c] != value;
                dst[c] = value;
            }
        }
        return changed;
    }
}
