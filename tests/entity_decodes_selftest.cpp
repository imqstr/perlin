#include "client/systems/entity/TextureDecodes.hpp"
#include <gtest/gtest.h>
#include <array>

using namespace perlin::entity;
using namespace std::chrono_literals;

TEST(EntityDecodes, KeepsOneTicketPerDecode) {
    // Compare the fused conversion with the two independent shader-pack images.
    for (size_t first = 0; first <= 256; ++first) {
        DecodedTexture t;
        t.body.width = 256;
        t.body.height = 1;
        for (size_t i = 0; i < 256; ++i) {
            auto a = static_cast<unsigned char>(i < first ? (i % 2 ? 255 : 0) : i);
            t.body.pixels.insert(t.body.pixels.end(), {4, 27, 99, a});
        }
        auto body = t.body.pixels, eyes = body;
        bool glow = false;
        for (size_t i = 3; i < body.size(); i += 4) {
            const bool lit = body[i] > 0 && body[i] < 255;
            glow |= lit;
            if (lit)
                body[i] = 255;
            eyes[i] = lit ? 255 : 0;
        }
        t.SplitEmissive();
        EXPECT_EQ(t.body.pixels, body);
        EXPECT_TRUE(glow ? t.eyes.pixels == eyes : t.eyes.pixels.empty());
    }
}

TEST(EntityDecodes, DecodesOnlyWhatIsStillWanted) {
    TextureDecodes queue;
    queue.Start();
    std::promise<void> running, release;
    auto started = running.get_future();
    auto gate = release.get_future().share();
    DecodedTexture out;
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (started.wait_for(1ms) != std::future_status::ready) {
        ASSERT_LT(std::chrono::steady_clock::now(), deadline);
        queue.Poll(
            "same",
            [&] {
                running.set_value();
                gate.wait();
                return DecodedTexture{};
            },
            out);
    }
    // Clear must finish while the old decode is still blocked.
    queue.Clear();
    release.set_value();
    std::atomic<unsigned> calls{0};
    auto load = [&] {
        ++calls;
        DecodedTexture d;
        d.found = true;
        return d;
    };
    while (!queue.Poll("same", load, out)) {
        ASSERT_LT(std::chrono::steady_clock::now(), deadline);
        std::this_thread::yield();
    }
    EXPECT_TRUE(out.found);
    EXPECT_EQ(calls, 1);

    std::array<bool, 192> done{};
    size_t complete = 0;
    while (complete < done.size()) {
        ASSERT_LT(std::chrono::steady_clock::now(), deadline);
        queue.BeginFrame();
        for (size_t i = 0; i < done.size(); ++i) {
            if (!done[i] && queue.Poll(std::to_string(i), load, out)) {
                EXPECT_TRUE(out.found);
                done[i] = true;
                ++complete;
            }
        }
        std::this_thread::yield();
    }
    queue.Shutdown();
    EXPECT_EQ(calls, done.size() + 1);
}
