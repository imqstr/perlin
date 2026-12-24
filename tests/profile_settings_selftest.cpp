#include "client/systems/diagnostics/ProfileSettings.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <initializer_list>
#include <string>
#include <vector>

using namespace perlin::diagnostics;
namespace {
    struct Arguments {
        explicit Arguments(std::initializer_list<const char*> args) {
            for (const char* arg : args)
                storage.emplace_back(arg);
            for (std::string& arg : storage)
                argv.push_back(arg.data());
        }

        Arguments(const Arguments&) = delete;
        Arguments& operator=(const Arguments&) = delete;

        std::vector<std::string> storage{"Perlin"};
        std::vector<char*> argv;
    };

    ProfileRequest Parse(std::initializer_list<const char*> args) {
        const Arguments input(args);
        ProfileRequest result;
        for (int i = 1; i < static_cast<int>(input.argv.size()); ++i) {
            EXPECT_EQ(ParseProfileArg(result, i, static_cast<int>(input.argv.size()), input.argv.data()),
                      ProfileArgResult::Consumed);
        }
        return result;
    }
    void Invalid(std::initializer_list<const char*> args) {
        const Arguments input(args);
        int i = 1;
        ProfileRequest result;
        EXPECT_EQ(ParseProfileArg(result, i, static_cast<int>(input.argv.size()), input.argv.data()),
                  ProfileArgResult::Invalid);
        EXPECT_EQ(i, 1);
        EXPECT_FALSE(result.statsSeconds);
    }
}

TEST(ProfileSettings, CommandLineAndEnvironment) {
    auto off = ResolveProfileSettings({}, {});
    EXPECT_FALSE(off.enabled);
    EXPECT_FALSE(off.views);
    EXPECT_EQ(off.statsSeconds, 0);
    auto normal = ResolveProfileSettings(Parse({"--profile"}), {});
    EXPECT_TRUE(normal.enabled);
    EXPECT_FALSE(normal.views);
    EXPECT_EQ(normal.statsSeconds, 5);
    auto envOnly = ResolveProfileSettings({}, {true, false, {}});
    EXPECT_TRUE(envOnly.enabled);
    EXPECT_FALSE(envOnly.views);
    EXPECT_EQ(envOnly.statsSeconds, 5);
    auto views = ResolveProfileSettings(Parse({"--profile-views"}), {});
    EXPECT_TRUE(views.enabled);
    EXPECT_TRUE(views.views);
    EXPECT_EQ(views.statsSeconds, 5);
    auto envViews = ResolveProfileSettings({}, {false, true, {}});
    EXPECT_TRUE(envViews.enabled);
    EXPECT_TRUE(envViews.views);
    auto normalOverride = ResolveProfileSettings(Parse({"--profile"}), {true, true, "3"});
    EXPECT_TRUE(normalOverride.enabled);
    EXPECT_FALSE(normalOverride.views);
    EXPECT_EQ(normalOverride.statsSeconds, 3);
    auto lastMode = ResolveProfileSettings(Parse({"--profile", "--profile-views"}), {});
    EXPECT_TRUE(lastMode.enabled);
    EXPECT_TRUE(lastMode.views);
    auto stats = ResolveProfileSettings(Parse({"--frame-stats", "2.5"}), {});
    EXPECT_FALSE(stats.enabled);
    EXPECT_FALSE(stats.views);
    EXPECT_EQ(stats.statsSeconds, 2.5);
    auto cliOverride = ResolveProfileSettings(Parse({"--profile", "--frame-stats", "7"}), {true, true, "2"});
    EXPECT_TRUE(cliOverride.enabled);
    EXPECT_FALSE(cliOverride.views);
    EXPECT_EQ(cliOverride.statsSeconds, 7);
    const auto invalidOverride = ResolveProfileSettings(Parse({"--frame-stats", "3"}), {false, true, "bad"});
    EXPECT_TRUE(invalidOverride.enabled);
    EXPECT_TRUE(invalidOverride.views);
    EXPECT_FALSE(invalidOverride.invalidStatsEnv);
    EXPECT_EQ(invalidOverride.statsSeconds, 3);
    for (const char* v : {"", "0", "-1", "inf", "nan", "1x", "301", "1e9999", "--profile"}) {
        auto invalid = ResolveProfileSettings({}, {false, false, v});
        EXPECT_TRUE(invalid.invalidStatsEnv);
        EXPECT_EQ(invalid.statsSeconds, 5);
        Invalid({"--frame-stats", v});
    }
}

TEST(ProfileSettings, RejectsBadArguments) {
    Invalid({"--frame-stats"});
    EXPECT_EQ(ParseStatsSeconds("1"), 1);
    EXPECT_EQ(ParseStatsSeconds("300"), 300);
    std::string unknown = "--join";
    char* argv[] = {unknown.data()};
    int i = 0;
    ProfileRequest request;
    EXPECT_EQ(ParseProfileArg(request, i, 1, argv), ProfileArgResult::Unhandled);
    EXPECT_EQ(i, 0);
}

TEST(ProfileSettings, ConfiguresTheProfiler) {
    // Exercise the actual production profiler with no environment flags, using CLI configuration.
    ConfigureProfile(Parse({"--profile", "--frame-stats", "5"}), {});
    EXPECT_TRUE(Profile().enabled);
    EXPECT_EQ(Profile().statsSeconds, 5);
    EXPECT_FALSE(Profile().views);
    auto& profiler = perlin::frame::Profiler::Get();
    EXPECT_TRUE(profiler.Enabled());
    using Clock = std::chrono::steady_clock;
    for (int frame = 0; frame < 239; ++frame) {
        profiler.Add(perlin::frame::Profiler::Logic, 0.1);
        EXPECT_FALSE(profiler.FinishFrame(Clock::now() - std::chrono::milliseconds(1)));
    }
    EXPECT_TRUE(profiler.FinishFrame(Clock::now() - std::chrono::milliseconds(1)));
    // A very low frame rate must also produce a report after five seconds.
    EXPECT_TRUE(profiler.FinishFrame(Clock::now() - std::chrono::seconds(6)));
}
