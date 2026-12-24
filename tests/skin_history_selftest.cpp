#include "client/systems/renderer/gpu/passes/RecentSkinJobs.hpp"
#include <gtest/gtest.h>
#include <array>
#include <random>
#include <vector>

using namespace perlin::gpu;
namespace {
    struct Params {
        uint32_t outBase, count, tint, flat;
    };
    struct Job {
        uint32_t skin;
        Params params;
        std::array<uint8_t, 64> bones;
        bool valid;
    };
}
TEST(SkinHistory, ReusesUnchangedJobsOnly) {
    SkinResultHistory<Params> history;
    SkinPoseBytes next;
    std::mt19937 rng(19721);
    std::vector<Job> previous, current;
    uint64_t jobs = 0, hits = 0;
    for (unsigned frame = 0; frame < 3000; ++frame) {
        current = previous;
        if (current.empty()) {
            current.resize(60);
            for (unsigned i = 0; i < current.size(); ++i) {
                auto& j = current[i];
                j.skin = i + 1;
                j.params = {i * 4096, 192, uint32_t(rng()), uint32_t(rng() % 2)};
                for (auto& b : j.bones)
                    b = static_cast<uint8_t>(rng());
                j.valid = true;
            }
        }
        if (frame % 23 == 0) {
            history.Clear();
            previous.clear();
        }
        for (auto& j : current) {
            if (rng() % 8 == 0)
                j.bones[rng() % j.bones.size()] ^= 1;
            if (rng() % 19 == 0)
                j.params.tint ^= 1;
            if (rng() % 31 == 0)
                j.skin ^= 0x100000u;
            if (rng() % 41 == 0)
                j.params.count ^= 4;
            const auto match = history.Matches(j.skin, j.params, j.bones.data(), j.bones.size());
            bool expected = false;
            for (const auto& old : previous)
                if (old.valid && old.skin == j.skin &&
                    std::memcmp(&old.params, &j.params, sizeof(Params)) == 0 && old.bones == j.bones)
                    expected = true;
            EXPECT_EQ(match, expected);
            EXPECT_FALSE(history.Matches(j.skin, j.params, j.bones.data(), j.bones.size() - 1));
            auto shifted = j.params;
            shifted.outBase += 1;
            EXPECT_FALSE(history.Matches(j.skin, shifted, j.bones.data(), j.bones.size()));
            j.valid = match || rng() % 37 != 0; // Dispatch can fail.
            ++jobs;
            hits += match;
        }
        next.Reset();
        history.BeginCommit();
        for (const auto& j : current)
            if (j.valid) {
                const auto offset = next.Append(j.bones.data(), j.bones.size());
                history.Remember(j.skin, j.params, offset, j.bones.size());
            }
        history.EndCommit(next);
        previous = current;
        if (frame % 17 == 0) {
            const auto token = previous[0].skin;
            history.Forget(token);
            for (auto& j : previous)
                if (j.skin == token)
                    j.valid = false;
        }
        if (frame % 71 == 0) {
            history.Clear();
            previous.clear();
        } // Abandoned/resized frame.
    }
    EXPECT_GT(hits, jobs / 2);
}
