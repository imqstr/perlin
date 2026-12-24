#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>
#include "client/systems/replay/Ffmpeg.hpp"
using namespace perlin::replay::ffmpeg;
namespace {
    TEST(Ffmpeg, ExportPlanning) {
        Settings settings;
        settings.ffmpegPath = "ffmpeg";
        Catalog catalog;
        catalog.available = true;
        catalog.encoders = {"h264_nvenc", "libopenh264"};
        catalog.muxers = {"mp4"};
        EncodePlan plan;
        std::vector<std::string> arguments;
        std::string error;
        const auto selects = [&](const std::string& expected) {
            if (!PlanEncode(settings, catalog, plan, error) || plan.encoder != expected ||
                !BuildArgs(settings, catalog, arguments, error))
                return false;
            const auto codec = std::ranges::find(arguments, "-c:v");
            return codec != arguments.end() && codec + 1 != arguments.end() && codec[1] == expected;
        };
        EXPECT_TRUE(selects("libopenh264"));
        settings.automaticHardware = true;
        EXPECT_TRUE(selects("h264_nvenc"));

        settings.codec = "unknown";
        settings.encoderOverride = "libopenh264";
        EXPECT_TRUE(selects("libopenh264"));
        settings.encoderOverride = "missing";
        EXPECT_FALSE(PlanEncode(settings, catalog, plan, error));
        EXPECT_EQ(error, "no encoder \"missing\" in this build");
        EXPECT_TRUE(plan.encoder.empty());
        EXPECT_FALSE(BuildArgs(settings, catalog, arguments, error));
        EXPECT_EQ(error, "this ffmpeg build has no encoder \"missing\"");
        EXPECT_FALSE(arguments.empty());

        settings.fps = std::numeric_limits<double>::quiet_NaN();
        EXPECT_FALSE(PlanEncode(settings, catalog, plan, error));
        EXPECT_EQ(error, "frame rate out of range");
        EXPECT_FALSE(BuildArgs(settings, catalog, arguments, error));
        EXPECT_EQ(error, "frame rate out of range");
        EXPECT_TRUE(arguments.empty());
    }

    TEST(Ffmpeg, ProResProfiles) {
        Settings settings;
        settings.ffmpegPath = "ffmpeg";
        settings.container = "mov";
        settings.codec = "prores";
        Catalog catalog;
        catalog.available = true;
        catalog.encoders = {"prores_ks"};
        catalog.muxers = {"mov"};

        struct Case {
            int crf;
            const char* profile;
        };
        constexpr Case boundaries[] = {
            {8, "4"}, {9, "3"}, {16, "3"}, {17, "2"}, {24, "2"}, {25, "1"}, {32, "1"}, {33, "0"},
        };
        for (const auto& [crf, expected] : boundaries) {
            settings.crf = crf;
            EncodePlan plan;
            std::string error;
            std::vector<std::string> arguments;
            ASSERT_TRUE(PlanEncode(settings, catalog, plan, error));
            ASSERT_TRUE(BuildArgs(settings, catalog, arguments, error));
            const auto profile = std::ranges::find_if(plan.options, [](const auto& option) {
                return option.first == "profile";
            });
            ASSERT_NE(profile, plan.options.end());
            ASSERT_EQ(profile->second, expected);
            const auto flag = std::ranges::find(arguments, "-profile:v");
            ASSERT_NE(flag, arguments.end());
            ASSERT_NE(flag + 1, arguments.end());
            ASSERT_EQ(flag[1], expected);
        }
    }

#ifdef PERLIN_TEST_EMBEDDED_FFMPEG
    // The same static SDK as Perlin, never the installed program.
    TEST(Ffmpeg, EmbeddedEncoders) {
        const perlin::test::TempDirectory temporary;
        const auto& dir = temporary.Path();
        const Catalog cat = QueryPreferred();
        ASSERT_TRUE(cat.available);
        ASSERT_TRUE(cat.builtin);
        struct Case {
            const char* container;
            const char* codec;
            const char* ext;
        };
        for (const Case c :
             {Case{"mp4", "mpeg4", "mp4"}, Case{"mkv", "ffv1", "mkv"}, Case{"mov", "prores", "mov"}}) {
            Settings s;
            s.container = c.container;
            s.codec = c.codec;
            s.width = 64;
            s.height = 48;
            s.inputWidth = 128;
            s.inputHeight = 96;
            s.fps = 240;
            s.outputPath = (dir / (std::string(c.codec) + "." + c.ext)).string();
            SCOPED_TRACE(c.codec);
            Encoder e;
            std::string error;
            ASSERT_TRUE(e.Start(s, cat, error)) << error;
            std::vector<uint8_t> pixels(128 * 96 * 4, 255);
            for (int frame = 0; frame < 12; ++frame) {
                for (size_t i = 0; i < pixels.size(); i += 4) {
                    pixels[i] = static_cast<uint8_t>(frame * 17);
                    pixels[i + 1] = static_cast<uint8_t>((i / 4) % 128);
                    pixels[i + 2] = static_cast<uint8_t>((i / 4) / 128);
                }
                ASSERT_TRUE(e.WriteFrame(pixels.data(), pixels.size())) << "frame " << frame;
            }
            ASSERT_TRUE(e.Finish(error)) << error;
            std::ifstream file(s.outputPath, std::ios::binary);
            char header[12]{};
            ASSERT_TRUE(file.read(header, sizeof header));
            EXPECT_GT(std::filesystem::file_size(s.outputPath), sizeof header);
            if (std::string_view(c.container) == "mkv")
                EXPECT_EQ(std::string_view(header, 4), "\x1a\x45\xdf\xa3");
            else
                EXPECT_EQ(std::string_view(header + 4, 4), "ftyp");
        }
    }
#endif
}

TEST(Ffmpeg, InstalledProgram) {
    const char* given = std::getenv("PERLIN_TEST_FFMPEG");
    if (!given)
        GTEST_SKIP() << "set PERLIN_TEST_FFMPEG to the ffmpeg program";
    const std::string path = given;
    const Catalog cat = Query(path);
    ASSERT_TRUE(cat.available);
    const perlin::test::TempDirectory temporary;
    const std::string dir = temporary.Path().string();
    {
        Settings s;
        s.ffmpegPath = path;
        s.container = "mp4";
        s.codec = "h264";
        s.width = 64;
        s.height = 48;
        s.inputWidth = 128;
        s.inputHeight = 96;
        s.fps = 23.976;
        s.outputPath = dir + "/ssaa.mp4";
        std::string err;
        Encoder e;
        EXPECT_TRUE(e.Start(s, cat, err)) << "ssaa start: " << err;
        std::vector<uint8_t> f(128 * 96 * 4, 200);
        for (int i = 0; i < 10; i++)
            e.WriteFrame(f.data(), f.size());
        EXPECT_TRUE(e.Finish(err)) << "ssaa: " << err;

        EXPECT_TRUE(WritePngBgra(dir + "/p.png", 128, 96, f.data(), 128 * 4, false, false));

        {
            Settings b;
            b.container = "builtin";
            b.width = 64;
            b.height = 48;
            b.inputWidth = 128;
            b.inputHeight = 96;
            b.fps = 30;
            b.outputPath = dir + "/builtin.avi";
            Encoder be;
            std::string e2;
            EXPECT_TRUE(be.Start(b, cat, e2)) << "builtin: " << e2;
            for (int i = 0; i < 5; i++)
                ASSERT_TRUE(be.WriteFrame(f.data(), f.size())) << "builtin write";
            EXPECT_TRUE(be.Finish(e2)) << "builtin finish: " << e2;
        }
        std::vector<uint8_t> d = DownscaleBgra(f.data(), 128, 96, 128 * 4, false, 64, 48);
        ASSERT_EQ(d.size(), 64 * 48 * 4);
        EXPECT_EQ(d[0], 200);
    }
    const int W = 130, H = 74;
    for (const Container& c : Containers()) {
        if (c.id == "custom")
            continue;
        std::vector<std::string> codecs = c.codecs;
        if (c.imageSequence)
            codecs = {""};
        for (const std::string& cid : codecs) {
            Settings s;
            s.ffmpegPath = path;
            s.container = c.id;
            s.codec = cid;
            s.width = W;
            s.height = H;
            s.fps = 30;
            s.crf = 23;
            std::string name = dir + "/t_" + c.id + "_" + cid;
            if (c.imageSequence) {
                std::filesystem::create_directories(name);
                s.outputPath = name + "/f_%05d." + c.ext;
            } else
                s.outputPath = name + "." + c.ext;
            std::string err;
            std::vector<std::string> a;
            if (!BuildArgs(s, cat, a, err))
                continue; // this build of ffmpeg has no such codec
            Encoder e;
            if (!e.Start(s, cat, err)) {
                ADD_FAILURE() << "start " << c.id << "/" << cid << ": " << err;
                continue;
            }
            std::vector<uint8_t> f(W * H * 4);
            for (int i = 0; i < 20; i++) {
                for (int p = 0; p < W * H; p++) {
                    f[p * 4] = i * 12;
                    f[p * 4 + 1] = p % W * 2;
                    f[p * 4 + 2] = p / W * 3;
                    f[p * 4 + 3] = 255;
                }
                if (!e.WriteFrame(f.data(), f.size()))
                    break;
            }
            if (!e.Finish(err)) {
                ADD_FAILURE() << c.id << "/" << cid << ": " << err;
            }
        }
    }
}
