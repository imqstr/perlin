#include "client/systems/renderer/gpu/mods/ModBindingCache.hpp"

#include <gtest/gtest.h>

TEST(ModBindingCache, SkipsRepeatedBindings) {
    using perlin::gpu::ModBindingCache;
    ModBindingCache cache;
    EXPECT_TRUE(cache.Pipeline(1));
    EXPECT_TRUE(cache.Uniform(2, 256));
    EXPECT_TRUE(cache.Textures(3));
    EXPECT_TRUE(cache.Storage(4));
    EXPECT_TRUE(cache.Vertex(0, 5, 0));
    EXPECT_TRUE(cache.Vertex(1, 5, 0));
    EXPECT_TRUE(cache.Index(6, 0, false));
    for (int i = 0; i < 100000; ++i) {
        EXPECT_FALSE(cache.Pipeline(1));
        EXPECT_FALSE(cache.Uniform(2, 256));
        EXPECT_FALSE(cache.Textures(3));
        EXPECT_FALSE(cache.Storage(4));
        EXPECT_FALSE(cache.Vertex(0, 5, 0));
        EXPECT_FALSE(cache.Index(6, 0, false));
    }
    EXPECT_TRUE(cache.Uniform(2, 512));
    EXPECT_TRUE(cache.Uniform(9, 512));
    EXPECT_TRUE(cache.Textures(11));
    EXPECT_TRUE(cache.Storage(12));
    EXPECT_TRUE(cache.Vertex(0, 5, 64));
    EXPECT_TRUE(cache.Vertex(0, 7, 64));
    EXPECT_TRUE(cache.Index(6, 0, true));
    EXPECT_TRUE(cache.Index(6, 4, true));
    EXPECT_TRUE(cache.Pipeline(10));
    EXPECT_TRUE(cache.Uniform(9, 512));
    EXPECT_TRUE(cache.Textures(11));
    EXPECT_TRUE(cache.Storage(12));
    EXPECT_TRUE(cache.Vertex(0, 7, 64));
    EXPECT_TRUE(cache.Index(6, 4, true));
    cache.Reset();
    EXPECT_TRUE(cache.Pipeline(10));
    EXPECT_TRUE(cache.Uniform(9, 512));
    EXPECT_TRUE(cache.Textures(11));
    EXPECT_TRUE(cache.Storage(12));
    EXPECT_TRUE(cache.Vertex(0, 7, 64));
    EXPECT_TRUE(cache.Index(6, 4, true));
}
