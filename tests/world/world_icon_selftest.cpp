#include "client/application/WorldIconCapture.hpp"
#include "util/JsonText.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

TEST(WorldIcon, IsTakenOncePerWorld) {
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{};
    for (bool initial : {true, false}) {
        bool hud = initial;
        perlin::WorldIconCapture capture;
        capture.Start(hud);
        ASSERT_FALSE(capture.Advance(start, true, false, hud));
        ASSERT_FALSE(capture.Advance(start + 3s, false, false, hud));
        ASSERT_FALSE(capture.Advance(start + 4s, true, false, hud));
        ASSERT_FALSE(capture.Advance(start + 8s, true, true, hud));
        ASSERT_EQ(hud, initial);
        for (int frame = 0; frame < 3; ++frame) {
            ASSERT_FALSE(capture.Advance(start + 9s, true, false, hud));
            ASSERT_FALSE(hud);
        }
        ASSERT_TRUE(capture.Advance(start + 9s, true, false, hud));
        ASSERT_FALSE(hud);
        ASSERT_FALSE(capture.Advance(start + 9s, true, false, hud));
        ASSERT_EQ(hud, initial);
        ASSERT_FALSE(capture.Active());
        capture.Start(hud);
        ASSERT_FALSE(capture.Advance(start, true, false, hud));
        ASSERT_FALSE(capture.Advance(start + 4s, true, false, hud));
        capture.Cancel(hud);
        ASSERT_EQ(hud, initial);
        ASSERT_FALSE(capture.Active());
    }
}

TEST(WorldIcon, QuotesItsPath) {
    using namespace std::chrono_literals;
    EXPECT_EQ(perlin::json::Quote("a\n\"b"), R"("a\n\"b")");
}

TEST(WorldIcon, AveragesTheMiddleOfThePicture) {
    constexpr uint32_t outW = perlin::kWorldIconWidth, outH = perlin::kWorldIconHeight;
    // Wider than 16:9, taller than 16:9 and smaller than the icon.
    for (const auto [w, h] : {std::array{1000u, 300u}, std::array{500u, 700u}, std::array{90u, 51u}}) {
        const uint32_t pitch = w * 4 + 12;
        std::vector<uint8_t> bgra(static_cast<size_t>(pitch) * h);
        uint32_t noise = 1;
        for (uint8_t& value : bgra)
            value = static_cast<uint8_t>((noise = noise * 1664525u + 1013904223u) >> 24);
        const bool wide = w * 9 / 16 > h;
        const uint32_t cw = wide ? h * 16 / 9 : w, ch = wide ? h : w * 9 / 16;
        const uint32_t x0 = (w - cw) / 2, y0 = (h - ch) / 2;
        const auto icon = perlin::WorldIconPixels(bgra.data(), w, h, pitch);
        ASSERT_EQ(icon.size(), static_cast<size_t>(outW) * outH * 3);
        size_t wrong = 0;
        for (uint32_t y = 0; y < outH; ++y)
            for (uint32_t x = 0; x < outW; ++x)
                for (uint32_t c = 0; c < 3; ++c) {
                    const uint32_t left = x0 + x * cw / outW, top = y0 + y * ch / outH;
                    const uint32_t right = std::max(left + 1, x0 + (x + 1) * cw / outW);
                    const uint32_t bottom = std::max(top + 1, y0 + (y + 1) * ch / outH);
                    uint32_t sum = 0;
                    for (uint32_t sy = top; sy < bottom; ++sy)
                        for (uint32_t sx = left; sx < right; ++sx)
                            sum += bgra[static_cast<size_t>(sy) * pitch + sx * 4 + 2 - c];
                    wrong += icon[(static_cast<size_t>(y) * outW + x) * 3 + c] !=
                             sum / ((right - left) * (bottom - top));
                }
        EXPECT_EQ(wrong, 0u) << w << 'x' << h;
    }
}
