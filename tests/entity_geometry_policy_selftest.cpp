#include "client/systems/entity/GeometryPolicy.hpp"

#include <gtest/gtest.h>

using namespace perlin::entity::policy;
TEST(EntityGeometryPolicy, MatchesBoneNamePatterns) {
    struct Case {
        const char* p;
        const char* b;
        bool match;
    };
    for (const auto& c :
         {Case{"*", "root", true}, Case{"helmet*", "helmet1", true}, Case{"*hat", "myhat", true},
          Case{"*sleeve*", "leftsleeve_overlay", true}, Case{"left*arm*", "left_upperarm", true},
          Case{"left*arm*", "rightarm", false}, Case{"root", "rooted", false}, Case{"", "", true},
          Case{"*", "", true}, Case{"a*b*c", "axbyc", true}, Case{"a*b*c", "axbyd", false}})
        ASSERT_EQ(BoneMatches(c.p, c.b), c.match);
    EXPECT_TRUE(ClassicName(""));
    EXPECT_TRUE(ClassicName("geometry.humanoid.customSlim"));
    EXPECT_FALSE(ClassicName("geometry.test:rig"));
    EXPECT_TRUE(ArmorCoversSkinLayer("hat", true, false, false, false));
    EXPECT_FALSE(ArmorCoversSkinLayer("hat", false, true, true, true));
    EXPECT_TRUE(ArmorCoversSkinLayer("leftsleeve", false, true, false, false));
    EXPECT_TRUE(ArmorCoversSkinLayer("rightpants", false, false, false, true));
    EXPECT_FALSE(ArmorCoversSkinLayer("head", true, true, true, true));
    EXPECT_FALSE(ArmorCoversSkinLayer("jacket", false, false, false, true));
}
