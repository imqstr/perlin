// Java special item models and display transforms: the shield must sit in the lower corner of the
// screen in first person (not cover the view), mirror for the off hand, and the conduit must be the
// centred 6x6x6 shell. Cube polygons must reproduce ModelPart.Cube's texture rectangles.
#include "client/systems/sprites/SpecialItemModels.hpp"
#include "client/systems/resources/TextureLoader.hpp"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <vector>

namespace {
    using perlin::itemdisplay::Entry;
    using perlin::itemdisplay::Transform;

    Transform Make(glm::vec3 r, glm::vec3 t, float s) {
        Transform x;
        x.present = true;
        x.rotation = r;
        x.translation = t;
        x.scale = glm::vec3(s);
        return x;
    }

    struct Bounds {
        glm::vec3 lo{1e9f}, hi{-1e9f};
    };

    Bounds Measure(const std::vector<perlin::ui::special::Part>& parts, const glm::mat4& m) {
        Bounds b;
        for (const auto& part : parts)
            for (const auto& q : part.quads)
                for (const glm::vec3& p : q.p) {
                    const glm::vec3 w = glm::vec3(m * glm::vec4(p, 1.0f));
                    b.lo = glm::min(b.lo, w);
                    b.hi = glm::max(b.hi, w);
                }
        return b;
    }

    bool Near(float a, float b) {
        return std::fabs(a - b) < 1e-4f;
    }
}

TEST(SpecialItemModel, IconsNeedVisiblePixels) {
    perlin::Texture icon;
    EXPECT_FALSE(perlin::ui::special::VisibleIcon({255, 255, 255, 0}));

    perlin::ui::special::ShieldIcon(icon);
    EXPECT_TRUE(perlin::ui::special::VisibleIcon(icon.pixels));
    EXPECT_EQ(icon.width, 16);
    EXPECT_EQ(icon.height, 16);
    EXPECT_EQ(icon.pixels[3], 0);
    EXPECT_EQ(icon.pixels[(8 * 16 + 8) * 4 + 3], 255);
}

TEST(SpecialItemModel, ShieldIsHeldBelowTheCrosshair) {
    Entry shield;
    shield.found = true;
    shield.kind = Entry::Kind::Special;
    shield.special = "shield";
    shield.firstRight = Make({0, 180, 5}, {-10, 1.75f, -10}, 1.25f);
    shield.firstLeft = Make({0, 180, 5}, {10, 0, -10}, 1.25f);
    shield.local = glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, -1.0f));
    shield.hasLocal = true;
    std::vector<perlin::ui::special::Part> parts;
    EXPECT_TRUE(perlin::ui::special::Build(shield, "minecraft:shield", parts));
    ASSERT_EQ(parts.size(), 1);
    EXPECT_EQ(parts[0].quads.size(), 12);

    // ItemInHandRenderer.applyItemArmTransform at rest, then ItemTransform.apply.
    for (const bool left : {false, true}) {
        const float side = left ? -1.0f : 1.0f;
        const glm::mat4 arm = glm::translate(glm::mat4(1.0f), glm::vec3(side * 0.56f, -0.52f, -0.72f));
        const Bounds b = Measure(
            parts, arm * perlin::itemdisplay::Pose(left ? shield.firstLeft : shield.firstRight, left));
        // Held to the side and below the crosshair, in front of the camera.
        EXPECT_TRUE(side * b.lo.x > 0.0f || side * b.hi.x > 0.0f);
        EXPECT_GT(side * (b.lo.x + b.hi.x) * 0.5f, 0.3f);
        EXPECT_LT(b.hi.y, 0.0f);
        EXPECT_LT(b.hi.z, -0.3f);
    }
}

TEST(SpecialItemModel, StatueStandsOnItsFeet) {
    std::vector<perlin::ui::special::Part> parts;

    Entry statue;
    statue.found = true;
    statue.kind = Entry::Kind::Special;
    statue.special = "copper_golem_statue";
    statue.hasLocal = true;
    statue.local =
        glm::scale(glm::translate(glm::mat4(1), glm::vec3(0.5f, 1.5f, 0.5f)), glm::vec3(1, -1, -1));
    statue.ground = Make({0, 0, 180}, {0, 0, 0}, 0.35f);
    EXPECT_TRUE(perlin::ui::special::Build(statue, "minecraft:copper_golem_statue", parts));
    const auto ground = perlin::itemdisplay::Pose(statue.ground, false);
    const auto bounds = Measure(parts, ground);
    EXPECT_NEAR(bounds.lo.y, -0.35f, 1e-4f);
    EXPECT_GT(bounds.hi.y, 0.17f);
    // The antenna is four pixels wide, while the two feet span eight pixels.
    float topWidth = 0, bottomWidth = 0;
    for (const auto& quad : parts.front().quads) {
        for (const auto& point : quad.p) {
            const auto v = ground * glm::vec4(point, 1);
            if (Near(v.y, bounds.hi.y))
                topWidth = std::max(topWidth, std::abs(v.x));
            if (Near(v.y, bounds.lo.y))
                bottomWidth = std::max(bottomWidth, std::abs(v.x));
        }
    }
    EXPECT_GT(topWidth, 0);
    EXPECT_LT(topWidth, bottomWidth);
    EXPECT_NEAR(bottomWidth, 0.35f * 4 / 16, 1e-4f);
}

TEST(SpecialItemModel, ConduitIsCentred) {
    std::vector<perlin::ui::special::Part> parts;

    Entry conduit;
    conduit.found = true;
    conduit.kind = Entry::Kind::Special;
    conduit.special = "conduit";
    conduit.local = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f));
    conduit.hasLocal = true;
    EXPECT_TRUE(perlin::ui::special::Build(conduit, "minecraft:conduit", parts));
    const Bounds c = Measure(parts, glm::mat4(1.0f));
    EXPECT_NEAR(c.lo.x, 5.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(c.hi.x, 11.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(c.lo.y, 5.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(c.hi.y, 11.0f / 16.0f, 1e-4f);
}

TEST(SpecialItemModel, ChestFillsItsBlock) {
    std::vector<perlin::ui::special::Part> parts;

    Entry chest;
    chest.found = true;
    chest.kind = Entry::Kind::Special;
    chest.special = "chest";
    chest.args["texture"] = "normal";
    EXPECT_TRUE(perlin::ui::special::Build(chest, "minecraft:chest", parts));
    const Bounds k = Measure(parts, glm::mat4(1.0f));
    EXPECT_NEAR(k.lo.x, 1.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(k.hi.x, 15.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(k.lo.y, 0.0f, 1e-4f);
    EXPECT_NEAR(k.hi.y, 14.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(k.hi.z, 1.0f, 1e-4f); // the latch faces south
}

TEST(SpecialItemModel, PotHasABodyAndANeck) {
    std::vector<perlin::ui::special::Part> parts;

    Entry pot;
    pot.found = true;
    pot.kind = Entry::Kind::Special;
    pot.special = "decorated_pot";
    EXPECT_TRUE(perlin::ui::special::Build(pot, "minecraft:decorated_pot", parts));
    ASSERT_EQ(parts.size(), 5);
    const Bounds b = Measure(parts, glm::mat4(1.0f));
    EXPECT_NEAR(b.lo.x, 1.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(b.hi.x, 15.0f / 16.0f, 1e-4f);
    EXPECT_NEAR(b.lo.y, 0.0f, 1e-4f);
    EXPECT_NEAR(b.hi.y, 19.9f / 16.0f, 1e-4f);
    EXPECT_EQ(parts[0].texture, "textures/blocks/decorated_pot_base");
    EXPECT_EQ(parts[1].texture, "textures/blocks/decorated_pot_side");
}

TEST(SpecialItemModel, PotShowsItsSherdsAllAround) {
    std::vector<perlin::ui::special::Part> parts;
    perlin::ui::special::AddDecoratedPot(
        parts, glm::mat4(1.0f),
        {"minecraft:angler_pottery_sherd", "minecraft:brick", "", "heart_pottery_sherd"});
    ASSERT_EQ(parts.size(), 5);
    const char* const textures[] = {"angler_pottery_pattern", "decorated_pot_side", "decorated_pot_side",
                                    "heart_pottery_pattern"};
    const glm::vec3 outward[] = {{-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}};
    for (size_t side = 0; side < 4; ++side) {
        const auto& part = parts[side + 1];
        EXPECT_EQ(part.texture, std::string("textures/blocks/") + textures[side]);
        ASSERT_EQ(part.quads.size(), 1);
        const auto& quad = part.quads[0];
        EXPECT_NEAR(glm::dot(quad.n, outward[side]), 1.0f, 1e-4f) << "side " << side;
        for (int i = 0; i < 4; ++i)
            EXPECT_NEAR(quad.uv[i].y, 1.0f - quad.p[i].y / 16.0f, 1e-4f);
        EXPECT_NEAR(quad.uv[1].x, 1.0f / 16.0f, 1e-4f) << "the pattern starts beside the clear edge";
        EXPECT_NEAR(quad.uv[0].x, 15.0f / 16.0f, 1e-4f);
    }
}

TEST(SpecialItemModel, CubeTexturesMatchJava) {
    // ModelPart.Cube: a 2x3x4 box at texOffs(10, 20) on a 64x64 texture.
    std::vector<perlin::attachable::Quad> quads;
    perlin::ui::special::AddJavaCube(quads, glm::mat4(1.0f), {0, 0, 0}, {2, 3, 4}, {10, 20}, {64, 64});
    ASSERT_EQ(quads.size(), 6);
    const auto uvBounds = [](const perlin::attachable::Quad& q) {
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (const glm::vec2& t : q.uv) {
            lo.x = std::min(lo.x, t.x * 64.0f);
            lo.y = std::min(lo.y, t.y * 64.0f);
            hi.x = std::max(hi.x, t.x * 64.0f);
            hi.y = std::max(hi.y, t.y * 64.0f);
        }
        return std::pair(lo, hi);
    };
    // down: (u+d, v)-(u+d+w, v+d); north: (u+d, v+d)-(u+d+w, v+d+h); south: (u+2d+w, v+d)-(u+2d+2w, v+d+h)
    auto [dl, dh] = uvBounds(quads[0]);
    EXPECT_NEAR(dl.x, 14, 1e-4f);
    EXPECT_NEAR(dl.y, 20, 1e-4f);
    EXPECT_NEAR(dh.x, 16, 1e-4f);
    EXPECT_NEAR(dh.y, 24, 1e-4f);
    auto [nl, nh] = uvBounds(quads[3]);
    EXPECT_NEAR(nl.x, 14, 1e-4f);
    EXPECT_NEAR(nl.y, 24, 1e-4f);
    EXPECT_NEAR(nh.x, 16, 1e-4f);
    EXPECT_NEAR(nh.y, 27, 1e-4f);
    auto [sl, sh] = uvBounds(quads[5]);
    EXPECT_NEAR(sl.x, 20, 1e-4f);
    EXPECT_NEAR(sl.y, 24, 1e-4f);
    EXPECT_NEAR(sh.x, 22, 1e-4f);
    EXPECT_NEAR(sh.y, 27, 1e-4f);
    EXPECT_LT(quads[3].n.z, -0.99f);
    EXPECT_GT(quads[5].n.z, 0.99f);
}

TEST(ItemDisplay, ContextsWithoutARowOfTheirOwnUseTheHand) {
    using perlin::itemdisplay::Context;
    using perlin::itemdisplay::Lookup;
    const auto model = [](const char* name, Context context) {
        return Lookup(name, context).model;
    };
    EXPECT_EQ(model("minecraft:stone", Context::Hand), "block/stone");
    EXPECT_EQ(model("minecraft:stone", Context::Ground), "block/stone");
    EXPECT_EQ(model("minecraft:stone", Context::Gui), "block/stone");
    EXPECT_EQ(model("minecraft:stone", Context::HandUse), "block/stone");
    EXPECT_EQ(model("minecraft:trident", Context::Hand), "item/trident_in_hand");
    EXPECT_EQ(model("minecraft:trident", Context::Ground), "item/trident");
    EXPECT_EQ(model("minecraft:trident", Context::HandUse), "item/trident_throwing");
    EXPECT_FALSE(Lookup("minecraft:no_such_item", Context::Gui).found);
}
