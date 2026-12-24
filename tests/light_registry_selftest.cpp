#include "world/level/lighting/LightRegistry.hpp"

#include <gtest/gtest.h>
#include <utility>

using namespace perlin;

TEST(LightRegistry, BehaviorPackChangesOnlyWhenItExists) {
    LightRegistry& registry = LightRegistry::Instance();
    const auto initial = registry.Generation();
    auto missing = LightRegistry::ReadBehaviorPack("");
    EXPECT_FALSE(missing.available);
    EXPECT_EQ(registry.Generation(), initial);
    registry.ApplyBehaviorPack(std::move(missing));
    EXPECT_EQ(registry.Generation(), initial);
    LightRegistry::BehaviorPack empty;
    empty.available = true;
    registry.ApplyBehaviorPack(std::move(empty));
    EXPECT_EQ(registry.Generation(), initial + 1);
}

TEST(LightRegistry, OcclusionIsCachedAndShared) {
    LightRegistry& registry = LightRegistry::Instance();

    constexpr uint16_t kSlab = 7;
    constexpr uint16_t kTwin = 8;
    constexpr uint16_t kOpen = 9;

    int computations = 0;
    bool invalidateDuringCompute = false;
    registry.SetOcclusion([&](uint16_t id, FaceOcclusion& out) {
        ++computations;
        if (invalidateDuringCompute) {
            invalidateDuringCompute = false;
            registry.Invalidate();
        }
        if (id == kOpen)
            return false;
        out.bits[0][0] = ~0ull;
        return true;
    });

    // A result computed across an invalidation must not be cached over it.
    invalidateDuringCompute = true;
    const FaceOcclusion* first = registry.Occlusion(kSlab);
    EXPECT_NE(first, nullptr);
    EXPECT_EQ(computations, 1);
    const FaceOcclusion* second = registry.Occlusion(kSlab);
    EXPECT_EQ(computations, 2);
    EXPECT_EQ(registry.Occlusion(kSlab), second);
    EXPECT_EQ(computations, 2);

    // Equal shapes share one stored entry, also after an invalidation.
    EXPECT_EQ(registry.Occlusion(kTwin), second);
    registry.Invalidate();
    EXPECT_EQ(registry.Occlusion(kSlab), second);
    EXPECT_EQ(first, second);

    // A block without occlusion is cached as such.
    const int before = computations;
    EXPECT_EQ(registry.Occlusion(kOpen), nullptr);
    EXPECT_EQ(registry.Occlusion(kOpen), nullptr);
    EXPECT_EQ(computations, before + 1);
}
