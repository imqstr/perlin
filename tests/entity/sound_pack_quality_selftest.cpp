#include "client/systems/audio/SoundEvents.hpp"
#include "client/systems/audio/MixGain.hpp"
#include "client/systems/config/AntiAliasing.hpp"
#include "client/systems/resources/PackRoots.hpp"

#include "../support/TestData.hpp"
#include <gtest/gtest.h>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>

using namespace perlin;
using namespace perlin::audio;

namespace {
    void Load(SoundEvents& events, std::string_view text) {
        json::Value doc;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(text, doc, error));
        events.Load(doc);
    }
}
TEST(SoundPackQuality, BlockSoundsInheritTheirDefaults) {
    SoundEvents events;
    Load(events, R"({
        "block_sounds":{
            "stone":{"volume":0.8,"pitch":[0.9,1.2],"events":{"hit":{"sound":"hit.stone","volume":0.25,"pitch":0.5},"break":"dig.stone"}},
            "derived":{"base":"stone"},"cycle":{"base":"loop"},"loop":{"base":"cycle"}},
        "interactive_sounds":{"block_sounds":{"stone":{"events":{"step":{"sound":"step.stone","volume":0.3}}}},
            "entity_sounds":{"entities":{"horse":{"volume":0.45,"events":{"step":{"default":"soft","wood":"wood"}}}}}},
        "entity_sounds":{"defaults":{"events":{"hurt":"old.hurt"}},"entities":{"cow":{"events":{"ambient":"moo"}},
            "cat":{"events":{"ambient":"meow"},"variants":{"map":{"baby":{"events":{"ambient":{"sound":"kitten","pitch":0.5}}}}}}}},
        "individual_event_sounds":{"events":{"explode":{"sound":"boom","volume":4}}},
        "individual_named_sounds":{"sounds":{"alias":{"sound":"moo","volume":0.4}}}
    })");
    EventSound s;
    EXPECT_TRUE(events.FindBlock("stone", "hit", s));
    EXPECT_EQ(s.sound, "hit.stone");
    EXPECT_NEAR(s.volumeLo, 0.25f, 1e-5f);
    EXPECT_NEAR(s.pitchLo, 0.5f, 1e-5f);
    EXPECT_TRUE(events.FindBlock("derived", "break", s));
    EXPECT_EQ(s.sound, "dig.stone");
    EXPECT_NEAR(s.volumeLo, 0.8f, 1e-5f);
    EXPECT_NEAR(s.pitchHi, 1.2f, 1e-5f);
    EXPECT_TRUE(events.FindBlock("derived", "step", s));
    EXPECT_EQ(s.sound, "step.stone");
    EXPECT_FALSE(events.FindBlock("cycle", "hit", s));
    EXPECT_TRUE(events.FindEntity("minecraft:horse", "step", s, false, "wood"));
    EXPECT_EQ(s.sound, "wood");
    EXPECT_NEAR(s.volumeLo, 0.45f, 1e-5f);
    EXPECT_TRUE(events.FindEntity("cat", "ambient", s, true));
    EXPECT_EQ(s.sound, "kitten");
    EXPECT_TRUE(s.babyVariant);
    EXPECT_NEAR(s.pitchLo, 0.5f, 1e-5f);
    EXPECT_TRUE(events.FindEntity("cow", "hurt", s));
    EXPECT_EQ(s.sound, "old.hurt");
    EXPECT_TRUE(events.FindIndividual("Explode"));
    EXPECT_NEAR(events.FindIndividual("Explode")->volumeLo, 4, 1e-5f);
    EXPECT_TRUE(events.FindNamed("alias"));
    EXPECT_NEAR(events.FindNamed("alias")->volumeLo, 0.4f, 1e-5f);
    Load(events,
         R"({"block_sounds":{"stone":{"events":{"hit":"","step":{"sound":"quiet.step","volume":[0.1,0.2]}}}},
        "entity_sounds":{"defaults":{"events":{"hurt":"new.hurt"}},"entities":{"cat":{"events":{"ambient":"new.meow"}}}},
        "individual_named_sounds":{"sounds":{"alias":""}}})");
    EXPECT_TRUE(events.FindBlock("derived", "hit", s));
    EXPECT_FALSE(s.Valid());
    EXPECT_TRUE(events.FindBlock("stone", "step", s));
    EXPECT_EQ(s.sound, "quiet.step");
    EXPECT_NEAR(s.volumeLo, 0.1f, 1e-5f);
    EXPECT_NEAR(s.volumeHi, 0.2f, 1e-5f);
    EXPECT_TRUE(events.FindEntity("cow", "hurt", s));
    EXPECT_EQ(s.sound, "new.hurt");
    EXPECT_TRUE(events.FindEntity("cat", "ambient", s, true));
    EXPECT_EQ(s.sound, "new.meow");
    EXPECT_TRUE(events.FindNamed("alias"));
    EXPECT_FALSE(events.FindNamed("alias")->Valid());
    EXPECT_EQ(packroots::Discover({"wrapper/sounds.json"}).size(), 1);
}

TEST(SoundPackQuality, FindsSoundRoots) {
    auto roots = packroots::Discover({"assets/minecraft/sounds.json"});
    ASSERT_EQ(roots.size(), 1);
    EXPECT_TRUE(roots[0].java);
    EXPECT_EQ(roots[0].prefix, "assets/minecraft/");
}

TEST(SoundPackQuality, VoiceGainAndStereo) {
    EXPECT_NEAR(VoiceGain(4.0f, 0.25f), 0.25f, 1e-5f);
    EXPECT_EQ(VoiceGain(1, 0), 0);
    float left = 1, right = 0.25f;
    NormalizeStereo(left, right);
    EXPECT_EQ(left, 0.5f);
    EXPECT_EQ(right, 0.125f);
    std::mt19937 rng(137);
    std::uniform_real_distribution<float> value(-100, 100);
    for (int i = 0; i < 100000; ++i) {
        const float a = value(rng), b = value(rng);
        left = a;
        right = b;
        NormalizeStereo(left, right);
        EXPECT_LE(std::abs(left), 1.000001f);
        EXPECT_LE(std::abs(right), 1.000001f);
        EXPECT_NEAR(left * b, right * a, 0.00003f);
    }
}

TEST(SoundPackQuality, AntialiasingLevels) {
    for (int level : antialiasing::kLevels) {
        EXPECT_EQ(antialiasing::FromSlider(antialiasing::ToSlider(level)), level);
        EXPECT_EQ(antialiasing::Parse(std::to_string(level)), level);
    }
    EXPECT_EQ(antialiasing::Parse("160"), -1);
    EXPECT_EQ(antialiasing::Parse("off"), 0);
    EXPECT_EQ(antialiasing::Clamp(1000), 16);
    EXPECT_EQ(antialiasing::Clamp(-10), 0);
    int last = 0;
    for (int i = 0; i <= 10000; ++i) {
        const int level = antialiasing::FromSlider(i / 10000.0f);
        EXPECT_GE(level, last);
        last = level;
    }
}

TEST(SoundPackQuality, VanillaSounds) {
    EventSound s;
    const std::string root = perlin::test::vanillaPack();
    if (root.empty())
        GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
    SoundEvents reference;
    std::ifstream f(root + "/sounds.json", std::ios::binary);
    EXPECT_TRUE(f.good());
    const std::string text{std::istreambuf_iterator<char>(f), {}};
    Load(reference, text);
    EXPECT_EQ(reference.BlockCount(), 140);
    EXPECT_TRUE(reference.FindBlock("normal", "hit", s));
    EXPECT_NEAR(s.volumeLo, 0.27f, 1e-5f);
    EXPECT_NEAR(s.pitchLo, 0.5f, 1e-5f);
    EXPECT_TRUE(reference.FindBlock("metal", "hit", s));
    EXPECT_NEAR(s.pitchLo, 0.75f, 1e-5f);
    EXPECT_NEAR(s.volumeLo, 0.3f, 1e-5f);
    EXPECT_TRUE(reference.FindBlock("metal", "step", s));
    EXPECT_NEAR(s.pitchLo, 1.5f, 1e-5f);
    EXPECT_NEAR(s.volumeLo, 0.35f, 1e-5f);
    EXPECT_TRUE(reference.FindBlock("amethyst_cluster", "hit", s));
    EXPECT_NEAR(s.pitchLo, 0.5f, 1e-5f);
    EXPECT_NEAR(s.pitchHi, 1.2f, 1e-5f);
    EXPECT_TRUE(reference.FindBlock("bamboo_sapling", "hit", s));
    EXPECT_FALSE(s.Valid());
    EXPECT_TRUE(reference.FindBlock("copper_chest", "break", s));
    EXPECT_EQ(s.sound, "dig.copper");
    EXPECT_TRUE(reference.FindEntity("cat", "ambient", s, true));
    EXPECT_EQ(s.sound, "mob.baby_cat.ambient");
    EXPECT_NEAR(s.pitchLo, 0.5f, 1e-5f);
    EXPECT_TRUE(reference.FindEntity("horse", "step", s, false, "wood"));
    EXPECT_EQ(s.sound, "mob.horse.wood");
    EXPECT_NEAR(s.volumeLo, 0.45f, 1e-5f);
    EXPECT_TRUE(reference.FindIndividual("explode"));
    EXPECT_NEAR(reference.FindIndividual("explode")->volumeLo, 4, 1e-5f);
}
