#include "../support/TempDirectory.hpp"
#include "client/systems/config/RenderResolution.hpp"
#include "client/systems/diagnostics/LogSnapshot.hpp"
#include "client/systems/hand/JumpTilt.hpp"
#include "client/platform/sdl/CursorCapturePolicy.hpp"
#include "client/systems/renderer/gpu/passes/UiTexturePolicy.hpp"
#include "util/AndroidDataPath.hpp"
#include "client/ui/Scrollbar.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace {
    using namespace perlin;

    TEST(SettingsDiagnostics, Resolution) {
        for (int i = 25; i <= 100; ++i) {
            EXPECT_EQ(resolution::FromSlider(resolution::ToSlider(i)), i);
            const auto mode = resolution::Select(i, false, "off", 100);
            EXPECT_EQ(mode.scale, i / 100.0f);
            EXPECT_EQ(mode.upscaler, (i < 100 ? 4 : 0));
            EXPECT_EQ(mode.sharpness, 0);
            for (auto method : {"bilinear", "bicubic", "fsr1", "temporal"}) {
                auto dyn = resolution::Select(i, true, method, 40, .5f);
                EXPECT_EQ(dyn.scale, std::min(i / 100.0f, .5f));
                EXPECT_EQ(dyn.sharpness, .4f);
                EXPECT_GT(dyn.upscaler, 0);
                auto ex = resolution::Select(i, true, method, 40, .5f, true);
                EXPECT_EQ(ex.scale, 1);
                EXPECT_EQ(ex.upscaler, 0);
                EXPECT_EQ(ex.sharpness, 0);
            }
        }
        EXPECT_EQ(resolution::FromStored(-1, 70, true), 70);
        EXPECT_EQ(resolution::FromStored(-1, 70, false), 100);
        EXPECT_EQ(resolution::FromStored(60, 70, false), 60);
        EXPECT_EQ(resolution::FromSlider(-1), 25);
        EXPECT_EQ(resolution::FromSlider(2), 100);
        EXPECT_EQ(resolution::FromSlider(std::numeric_limits<float>::quiet_NaN()), 100);
        EXPECT_EQ(resolution::Select(100, true, "temporal", 0).upscaler, 3);
        EXPECT_EQ(resolution::Select(100, true, "taa", 0).upscaler, 3);
        EXPECT_EQ(resolution::Select(100, true, "fsr1", 0).upscaler, 2);
        EXPECT_EQ(resolution::Select(100, true, "bicubic", 0).upscaler, 1);
        EXPECT_EQ(resolution::Select(100, true, "bilinear", 0).upscaler, 4);
        const auto unknown = resolution::Select(50, true, "unknown", 80, 0.25f);
        EXPECT_EQ(unknown.scale, 0.5f);
        EXPECT_EQ(unknown.upscaler, 4);
        EXPECT_EQ(unknown.sharpness, 0);
    }

    TEST(SettingsDiagnostics, JumpTilt) {
        const auto up = jump_tilt::Tick(0, false, .42), down = jump_tilt::Tick(0, false, -.4);
        EXPECT_LT(up, 0);
        EXPECT_GT(down, 0);
        EXPECT_EQ(jump_tilt::Angle(false, up, down, .5f), 0);
        EXPECT_EQ(jump_tilt::Angle(true, up, down, 0), up);
        EXPECT_NEAR(jump_tilt::Angle(true, up, down, 1), down, .00001f);
        float landed = down;
        for (int i = 0; i < 20; ++i)
            landed = jump_tilt::Tick(landed, true, 0);
        EXPECT_LT(std::abs(landed), .00001f);
    }

    TEST(SettingsDiagnostics, CursorCapture) {
        for (int bits = 0; bits < 16; ++bits) {
            bool requested = bits & 1, focus = bits & 2, touch = bits & 4, free = bits & 8;
            EXPECT_EQ(platform::RestoreAfterText(requested, focus, touch, free), (bits == 3));
        }
        for (int bits = 0; bits < 128; ++bits) {
            EXPECT_EQ(platform::WantsNativeCapture(bits & 1, bits & 2, bits & 4, bits & 8, bits & 16,
                                                   bits & 32, bits & 64),
                      (bits == 3));
        }
        std::optional<platform::CursorPosition> savedCursor = platform::CursorPosition{70, 50};
        auto menuCursor = platform::TakeCursorReturnPosition(savedCursor, true, 320, 200);
        ASSERT_TRUE(menuCursor);
        EXPECT_EQ(menuCursor->x, 70);
        EXPECT_EQ(menuCursor->y, 50);
        EXPECT_FALSE(savedCursor);
        EXPECT_FALSE(platform::TakeCursorReturnPosition(savedCursor, true, 320, 200));
        savedCursor = platform::CursorPosition{70, 50};
        EXPECT_FALSE(platform::TakeCursorReturnPosition(savedCursor, false, 320, 200));
        EXPECT_FALSE(savedCursor);
        savedCursor = platform::CursorPosition{70, 50};
        menuCursor = platform::TakeCursorReturnPosition(savedCursor, true, 30, 20);
        ASSERT_TRUE(menuCursor);
        EXPECT_EQ(menuCursor->x, 29);
        EXPECT_EQ(menuCursor->y, 19);
        savedCursor = platform::CursorPosition{70, 50};
        EXPECT_FALSE(platform::TakeCursorReturnPosition(savedCursor, true, 0, 0));
        EXPECT_FALSE(savedCursor);
    }

    TEST(SettingsDiagnostics, UiTextures) {
        namespace tex = gpu::ui_texture;
        EXPECT_TRUE(tex::ValidBinding(0, false));
        EXPECT_FALSE(tex::ValidBinding(7, false));
        EXPECT_TRUE(tex::ValidBinding(7, true));
        EXPECT_TRUE(tex::ValidUpdate(16, 16, 0, 0, 16, 16, 0));
        EXPECT_TRUE(tex::ValidUpdate(16, 16, 15, 15, 1, 1, 4));
        EXPECT_FALSE(tex::ValidUpdate(16, 16, 15, 15, 2, 1, 8));
        EXPECT_FALSE(tex::ValidUpdate(UINT32_MAX, 16, INT_MAX, 0, INT_MAX, 1, 0));
        EXPECT_FALSE(tex::ValidUpdate(16, 16, 0, 0, 4, 4, 15));
        EXPECT_FALSE(tex::ValidUpdate(16, 16, 0, 0, 4, 4, -1));
        EXPECT_FALSE(tex::ValidUpdate(16, 16, -1, 0, 1, 1, 4));
        EXPECT_EQ(tex::MaxMips(256, 256), 9);
        EXPECT_EQ(tex::PackedBytes(4, 4, 3), 84);
        EXPECT_EQ(tex::PackedBytes(3, 5, 3), 72);
        EXPECT_EQ(tex::PackedBytes(3, 5, 4), 0);
        EXPECT_EQ(tex::PackedBytes(UINT32_MAX, UINT32_MAX, 1), 0);
        for (uint32_t w = 1; w <= 64; ++w)
            for (uint32_t h = 1; h <= 64; ++h) {
                size_t expected = 0;
                uint32_t x = w, y = h;
                for (uint32_t l = 1; l <= tex::MaxMips(w, h); ++l) {
                    expected += size_t(x) * y * 4;
                    EXPECT_EQ(tex::PackedBytes(w, h, l), expected);
                    x = std::max(1u, x / 2);
                    y = std::max(1u, y / 2);
                }
            }
    }

    TEST(SettingsDiagnostics, LogViewer) {
        const perlin::test::TempDirectory temporary;
        const auto& tmp = temporary.Path();
        const auto path = tmp / "perlin.log";
        EXPECT_FALSE(diagnostics::ReadLogSnapshot(path).available);
        const auto put = [&](std::string_view text) {
            std::ofstream out(path, std::ios::binary);
            out.write(text.data(), text.size());
        };
        put("");
        EXPECT_TRUE(diagnostics::ReadLogSnapshot(path).available);
        EXPECT_TRUE(diagnostics::ReadLogSnapshot(path).text.empty());
        put("old\nhello\nnew\n");
        auto tail = diagnostics::ReadLogSnapshot(path, 10);
        EXPECT_TRUE(tail.available);
        EXPECT_TRUE(tail.truncated);
        EXPECT_EQ(tail.text, "hello\nnew\n");
        EXPECT_EQ(diagnostics::ReadLogSnapshot(path, 8).text, "new\n");
        put(std::string(300000, 'x'));
        tail = diagnostics::ReadLogSnapshot(path);
        EXPECT_TRUE(tail.truncated);
        EXPECT_EQ(tail.text.size(), diagnostics::kLogSnapshotBytes);
        put(std::string_view("a\0b", 3));
        EXPECT_EQ(diagnostics::ReadLogSnapshot(path).text, "a?b");
        tail = diagnostics::ReadLogSnapshot(path, 0);
        EXPECT_TRUE(tail.available);
        EXPECT_TRUE(tail.truncated);
        EXPECT_TRUE(tail.text.empty());
        put("x\xc3\xa9Z\n");
        EXPECT_EQ(diagnostics::ReadLogSnapshot(path, 3).text, "Z\n");
        EXPECT_EQ(diagnostics::ReadLogSnapshot(path, 4).text, "\xc3\xa9Z\n");

        const auto fixedWidth = [](uint32_t) {
            return 1.0f;
        };
        const auto tabs = diagnostics::WrapLog("x\t\x01", 3.0f, fixedWidth);
        ASSERT_EQ(tabs.size(), 2);
        EXPECT_EQ(tabs[0], "x  ");
        EXPECT_EQ(tabs[1], "  ?");
        const auto carriageReturn = diagnostics::WrapLog("x\r", 1.0f, fixedWidth);
        ASSERT_EQ(carriageReturn.size(), 1);
        EXPECT_EQ(carriageReturn[0], "x");
        auto lines = diagnostics::WrapLog("ab\r\n\xc3\xa9"
                                          "cd\n",
                                          2.0f, fixedWidth);
        ASSERT_EQ(lines.size(), 4);
        EXPECT_EQ(lines[0], "ab");
        EXPECT_EQ(lines[1], "\xc3\xa9"
                            "c");
        EXPECT_EQ(lines[2], "d");
        EXPECT_TRUE(lines[3].empty());
        auto layout = diagnostics::LayoutLog(320, 180, 1000);
        EXPECT_GT(layout.maxScroll, 0);
        EXPECT_LT(layout.copyX, layout.doneX);
        EXPECT_LE(layout.buttonY + 20, 180);
        auto scrollbar =
            ui::MakeScrollbar(layout.x + layout.width - 8, layout.top, layout.bottom - layout.top,
                              1000 * layout.lineHeight + 8, 0, layout.maxScroll);
        ui::ScrollbarDrag drag;
        float scroll = 0;
        EXPECT_TRUE(drag.Update(scrollbar, scrollbar.x + 1, scrollbar.top + 1, true, true, scroll));
        EXPECT_TRUE(
            drag.Update(scrollbar, scrollbar.x + 1, scrollbar.top + scrollbar.h, false, true, scroll));
        EXPECT_EQ(scroll, layout.maxScroll);
        EXPECT_TRUE(drag.Update(scrollbar, 0, 0, false, false, scroll));
        EXPECT_FALSE(drag.active);
    }

    TEST(SettingsDiagnostics, AndroidRelocation) {
        const perlin::test::TempDirectory temporary;
        const auto& tmp = temporary.Path();
        std::filesystem::create_directories(tmp / "skins");
        {
            std::ofstream file(tmp / "skins/test.png");
            file << "skin";
        }
        for (const auto old :
             {"/storage/emulated/0/games/Perlin/skins/test.png",
              "/storage/emulated/0/Android/data/io.perlin.client/files/Perlin/skins/test.png"})
            EXPECT_EQ(paths::RelocateAndroidDataPath(old, tmp.string()),
                      (tmp / "skins/test.png").generic_string());
        EXPECT_EQ(paths::RelocateAndroidDataPath("/storage/emulated/0/Pictures/test.png", tmp.string()),
                  "/storage/emulated/0/Pictures/test.png");
        EXPECT_EQ(paths::RelocateAndroidDataPath("/storage/emulated/0/games/Perlin/skins/../skins/test.png",
                                                 tmp.string()),
                  "/storage/emulated/0/games/Perlin/skins/../skins/test.png");
    }
}
