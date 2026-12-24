#include "client/systems/resources/JavaPack.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <string_view>

using namespace perlin;

namespace {

    bool HasSource(std::string_view request, std::string_view path) {
        return std::ranges::any_of(javapack::Sources(std::string(request)), [&](const auto& source) {
            return source.path == path && source.Whole();
        });
    }

    struct Layer {
        bool java, base;
        int overlay; // -1: absent; 0: fully transparent; otherwise opaque marker
    };

    javapack::GrassLayers Resolve(std::initializer_list<Layer> layers) {
        const auto* data = layers.begin();
        return javapack::ResolveGrassLayers(
            layers.size(),
            [&](size_t i) {
                return data[i].java;
            },
            [&](size_t i) {
                return data[i].base;
            },
            [&](size_t i, Texture& out) {
                if (data[i].overlay < 0)
                    return false;
                out = {1,
                       1,
                       {static_cast<unsigned char>(data[i].overlay), 17, 29,
                        static_cast<unsigned char>(data[i].overlay ? 255 : 0)}};
                return true;
            });
    }
}

TEST(JavaGrassPack, KnowsBothTextureNames) {
    for (const auto& [request, legacy, modern] :
         {std::array{"textures/blocks/grass_side.png", "textures/blocks/grass_side.png",
                     "textures/block/grass_block_side.png"},
          std::array{"textures/blocks/grass_side_overlay.png", "textures/blocks/grass_side_overlay.png",
                     "textures/block/grass_block_side_overlay.png"},
          std::array{"textures/blocks/grass_block_side_overlay.png", "textures/blocks/grass_side_overlay.png",
                     "textures/block/grass_block_side_overlay.png"},
          std::array{"textures/blocks/grass_block_side.png", "textures/blocks/grass_side.png",
                     "textures/block/grass_block_side.png"}}) {
        EXPECT_TRUE(HasSource(request, legacy)) << "missing legacy grass texture alias";
        EXPECT_TRUE(HasSource(request, modern)) << "missing modern grass texture alias";
    }
}

TEST(JavaGrassPack, LayersInheritWhatTheyLack) {
    auto result = Resolve({{true, true, 63}});
    EXPECT_TRUE(result.baseIsJava) << "Java base and overlay were not both selected";
    EXPECT_EQ(result.overlay.pixels, (std::vector<unsigned char>{63, 17, 29, 255}));
    result = Resolve({{true, true, -1}, {true, false, 91}});
    EXPECT_TRUE(result.baseIsJava) << "base-only pack failed to inherit a lower Java overlay";
    ASSERT_FALSE(result.overlay.pixels.empty());
    EXPECT_EQ(result.overlay.pixels[0], 91);
    result = Resolve({{true, false, 55}, {true, true, 91}});
    EXPECT_TRUE(result.baseIsJava) << "overlay-only pack failed to inherit a lower Java base";
    ASSERT_FALSE(result.overlay.pixels.empty());
    EXPECT_EQ(result.overlay.pixels[0], 55);
    result = Resolve({{false, true, -1}, {true, true, 91}});
    EXPECT_FALSE(result.baseIsJava) << "native base did not block lower Java art";
    EXPECT_TRUE(result.overlay.pixels.empty());
    result = Resolve({{true, false, 55}, {false, true, -1}, {true, true, 91}});
    EXPECT_FALSE(result.baseIsJava) << "higher Java overlay failed to inherit a native base";
    ASSERT_FALSE(result.overlay.pixels.empty());
    EXPECT_EQ(result.overlay.pixels[0], 55);
    result = Resolve({{true, true, 0}, {true, true, 91}});
    EXPECT_TRUE(result.baseIsJava)
        << "explicitly transparent Java overlay incorrectly inherited a lower overlay";
    EXPECT_EQ(result.overlay.pixels, (std::vector<unsigned char>{0, 17, 29, 0}));
    result = Resolve({{true, true, -1}});
    EXPECT_TRUE(result.baseIsJava) << "base-only pack did not request a vanilla fallback";
    EXPECT_TRUE(result.overlay.pixels.empty());
    result = Resolve({{true, false, 75}});
    EXPECT_FALSE(result.baseIsJava) << "overlay-only pack did not request a vanilla base fallback";
    ASSERT_FALSE(result.overlay.pixels.empty());
    EXPECT_EQ(result.overlay.pixels[0], 75);
    result = Resolve({{true, false, -1}, {false, false, -1}});
    EXPECT_FALSE(result.baseIsJava) << "unrelated packs changed grass side resolution";
    EXPECT_TRUE(result.overlay.pixels.empty());
}
