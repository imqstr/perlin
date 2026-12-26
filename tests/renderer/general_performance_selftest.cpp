#include "util/PerformancePolicy.hpp"
#include "client/systems/renderer/gpu/passes/PostEffectPlan.hpp"
#include "util/BuildTitle.hpp"
#include "client/systems/multiplayer/ModChannelQueue.hpp"
#include "client/systems/renderer/gpu/pack/PackEntityPolicy.hpp"

#include <gtest/gtest.h>

using namespace perlin;
using namespace std::chrono;
TEST(FrameDeadline, FollowsTheSteps) {
    using C = steady_clock;
    using performance::NextFrameDeadline;
    auto start = C::time_point{} + seconds(10);
    auto step = milliseconds(10);
    EXPECT_EQ(NextFrameDeadline<C>(start - step, start, start, step), start + step);
    EXPECT_EQ(NextFrameDeadline<C>(start, start, start + milliseconds(3), step), start + step);
    EXPECT_EQ(NextFrameDeadline<C>(start, start, start + milliseconds(50), step), start + milliseconds(50));
    EXPECT_EQ(NextFrameDeadline<C>(start + seconds(3), start, start, step), start + step);
}

TEST(PostEffects, PluginsAndJavaChains) {
    gpu::PostEffectInputs in;
    in.width = 1920;
    in.height = 1080;
    in.renderScale = 1;
    in.upscaler = 3;
    in.hasPostProgram = true;
    in.hasTemporalProgram = true;
    auto post = gpu::ChoosePostEffects(in);
    EXPECT_TRUE(post.active);
    EXPECT_TRUE(post.temporal);
    EXPECT_FALSE(post.scaled);
    EXPECT_EQ(post.w, 1920);
    EXPECT_EQ(post.h, 1080);
    in.javaChainReady = true;
    EXPECT_TRUE(gpu::ChoosePostEffects(in).temporal);
    in.disableUpscale = true;
    EXPECT_FALSE(gpu::ChoosePostEffects(in).temporal);
    EXPECT_EQ(build::WindowTitle("1.0.0", "main", "3fd392abc"), "Perlin 1.0.0 (3fd392/main)");
    EXPECT_EQ(build::WindowTitle("1.0.0", "v1.0.0", "abcdef123"), "Perlin 1.0.0 (abcdef/v1.0.0)");
    EXPECT_EQ(build::WindowTitle("1.0.0", ""), "Perlin 1.0.0 (dev)");
    EXPECT_FALSE(gpu::ReversePackWinding(-1));
    EXPECT_TRUE(gpu::ReversePackWinding(1));
    // A mirrored model must still show its outside as the front face.
    EXPECT_EQ(gpu::PackCorner(0, -1), 0);
    EXPECT_EQ(gpu::PackCorner(1, -1), 2);
    EXPECT_EQ(gpu::PackCorner(2, -1), 1);
    EXPECT_EQ(gpu::PackCorner(1, 1), 1);
    EXPECT_EQ(gpu::PackCull(conduit::cull_mode::front, -1), conduit::cull_mode::back);
    EXPECT_EQ(gpu::PackCull(conduit::cull_mode::back, 1), conduit::cull_mode::back);
    EXPECT_EQ(gpu::PackCull(conduit::cull_mode::none, -1), conduit::cull_mode::none);
    EXPECT_EQ(gpu::PackTangentSign(-1), -1);
    EXPECT_EQ(gpu::PackTangentSign(1), 1);
    EXPECT_TRUE(gpu::PackGlintWritesAttachment(false, 0));
    EXPECT_FALSE(gpu::PackGlintWritesAttachment(false, 1));
    EXPECT_TRUE(gpu::PackGlintWritesAttachment(true, 1));
}

TEST(ModChannelQueue, KeepsItsLimits) {
    ModChannelQueue messages;
    EXPECT_FALSE(messages.Push("other:mod", "test"));
    EXPECT_FALSE(messages.Push("perlin:", ""));
    EXPECT_TRUE(messages.Push("perlin:perlin:content", std::string(1u << 20, 'x')));
    EXPECT_FALSE(messages.Push("perlin:mod", std::string(1u << 20, 'x')));
    EXPECT_TRUE(messages.Push("perlin:mod", "hello"));
    auto batch = messages.Take();
    ASSERT_EQ(batch.size(), 2);
    EXPECT_EQ(batch[1].data, "hello");
    EXPECT_EQ(messages.Bytes(), 0);
    for (size_t i = 0; i < ModChannelQueue::MaxMessages; ++i)
        EXPECT_TRUE(messages.Push("perlin:mod", ""));
    EXPECT_FALSE(messages.Push("perlin:mod", ""));
    messages.Clear();
    EXPECT_EQ(messages.Bytes(), 0);
    EXPECT_TRUE(messages.Take().empty());
}
