#include "client/systems/actor/EntityTracker.hpp"

#include <gtest/gtest.h>

using namespace perlin::entity;

TEST(SkinLifetime, DepartedPlayersReleaseTheirSkin) {
    EntityTracker tracker;
    for (int i = 0; i < 2048; ++i) {
        auto skin = std::make_shared<SkinData>();
        skin->skinRgba.resize(128 * 128 * 4);
        std::weak_ptr<const SkinData> owner = skin;
        const auto uuid = std::to_string(i);
        tracker.SetSkin(uuid, std::move(skin));
        tracker.RemoveSkin(uuid);
        EXPECT_TRUE(owner.expired()) << "departed tab-list skin retained";
    }
}

TEST(SkinLifetime, VisibleActorsKeepTheirSkin) {
    EntityTracker tracker;
    auto skin = std::make_shared<SkinData>();
    std::weak_ptr<const SkinData> owner = skin;
    tracker.SetSkin("visible", std::move(skin));
    tracker.AddPlayer(10, 20, "visible", "player", {}, 0, 0, 0, 0, "");
    tracker.RemoveSkin("visible");
    EXPECT_FALSE(owner.expired()) << "tab removal discarded a visible actor's skin";
    auto replacement = std::make_shared<SkinData>();
    std::weak_ptr<const SkinData> replacementOwner = replacement;
    tracker.SetSkin("visible", std::move(replacement), false);
    EXPECT_TRUE(owner.expired()) << "skin replacement retained old skin";
    tracker.Remove(20);
    EXPECT_TRUE(replacementOwner.expired()) << "skin update recreated a removed tab-list cache entry";
    const auto one = std::make_shared<SkinData>(), two = std::make_shared<SkinData>();
    EXPECT_NE(one->serial, two->serial) << "skin cache serial collision";
}

TEST(SkinLifetime, SerialsAreUnique) {
    EntityTracker tracker;
    const auto one = std::make_shared<SkinData>(), two = std::make_shared<SkinData>();
    EXPECT_NE(one->serial, 0) << "skin cache serial collision";
    tracker.SetSkin("same", one);
    tracker.AddPlayer(100, 200, "same", "one", {}, 0, 0, 0, 0, "minecraft:sword");
}

TEST(SkinLifetime, ReaddedActorsStartFresh) {
    EntityTracker tracker;
    const auto one = std::make_shared<SkinData>(), two = std::make_shared<SkinData>();
    EXPECT_NE(one->serial, 0) << "skin cache serial collision";
    tracker.SetSkin("same", one);
    tracker.AddPlayer(100, 200, "same", "one", {}, 0, 0, 0, 0, "minecraft:sword");
    tracker.SetNameTag(100, "old name");
    Entity a;
    EXPECT_TRUE(tracker.Find(100, a)) << "spawn skin missing";
    EXPECT_EQ(a.skin, one);
    EXPECT_NE(a.spawnSerial, 0);
    const auto serial = a.spawnSerial;
    tracker.AddPlayer(101, 200, "same", "one", {}, 0, 0, 0, 0, "");
    EXPECT_FALSE(tracker.Find(100, a)) << "old actor retained";
    EXPECT_TRUE(tracker.Find(101, a));
    EXPECT_NE(a.spawnSerial, serial);
    EXPECT_TRUE(a.nameTag.empty());
    tracker.AddPlayer(102, 201, "same", "other", {}, 0, 0, 0, 0, "");
    EXPECT_EQ(tracker.Count(), 2) << "different actors sharing UUID incorrectly merged";
    tracker.SetNameTag(101, "stale");
    tracker.SetArmor(101, 0, "minecraft:diamond_helmet");
    tracker.AddPlayer(101, 300, "different", "new", {}, 0, 0, 0, 0, "");
    tracker.Remove(200);
    EXPECT_TRUE(tracker.Find(101, a)) << "recycled runtime inherited state or removed by old identity";
    EXPECT_EQ(a.uniqueId, 300);
    EXPECT_FALSE(a.skin);
    EXPECT_TRUE(a.nameTag.empty());
    EXPECT_TRUE(a.armor[0].empty());
    const auto before = a.spawnSerial;
    tracker.SetNameTag(101, "retained");
    tracker.AddPlayer(101, 300, "different", "new", {}, 0, 0, 0, 0, "");
    EXPECT_TRUE(tracker.Find(101, a)) << "duplicate add lost live metadata";
    EXPECT_EQ(a.spawnSerial, before);
    EXPECT_EQ(a.nameTag, "retained");
    tracker.SetHealth(101, 0);
    tracker.Remove(300);
    tracker.AddPlayer(103, 300, "different", "respawn", {}, 0, 0, 0, 0, "");
    EXPECT_FALSE(tracker.Find(101, a)) << "old corpse survived respawn";
    EXPECT_TRUE(tracker.Find(103, a));
    EXPECT_FALSE(a.dying);
    tracker.SetSelf(103, "different");
    tracker.SetSelf(102, "same");
    EXPECT_TRUE(tracker.Find(103, a)) << "old local runtime still marked self";
    EXPECT_FALSE(a.isSelf);
}
