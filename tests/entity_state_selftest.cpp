#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/entity/HeldItemView.hpp"
#include "network/bedrock/EntityMetadata.hpp"
#include "network/Stream.hpp"
#include "protocol/Packets.hpp"
#include <gtest/gtest.h>
#include <bit>
using namespace perlin;
using namespace perlin::proto;

TEST(EntityState, ReadsPoseFlagsFromMetadata) {
    namespace flag = entity::flag;
    static_assert(flag::Swimming == FlagsMetadataFlags1::Swimming);
    static_assert(flag::SpinAttack == FlagsMetadataFlags1::SpinAttack);
    static_assert(flag::HasCollision == FlagsMetadataFlags1::HasCollision);
    static_assert(flag::Gravity == FlagsMetadataFlags1::AffectedByGravity);
    static_assert(flag::Eating == FlagsMetadataFlags1::Eating);
    static_assert(FlagsMetadataFlags2::Sleeping == (1ull << 12));
    static_assert(FlagsMetadataFlags2::Blocking == (1ull << 8));
    static_assert(FlagsMetadataFlags2::Crawling == (1ull << 50));
    static_assert(FlagsMetadataFlags2::PushTowardsClosestSpace == (1ull << 45));
    SetEntityDataPacket sent;
    sent.runtimeEntityId = 17;
    const uint64_t flags = FlagsMetadataFlags1::Eating | FlagsMetadataFlags1::Swimming |
                           FlagsMetadataFlags1::Sneaking | FlagsMetadataFlags1::Action;
    MetadataDictionaryEntry lower;
    lower.key = MetadataDictionaryEntryKey::Flags;
    lower.type = MetadataDictionaryEntryType::Long;
    lower.value.emplace<1>(std::bit_cast<int64_t>(flags));
    MetadataDictionaryEntry upper;
    upper.key = MetadataDictionaryEntryKey::FlagsExtended;
    upper.type = MetadataDictionaryEntryType::Long;
    const uint64_t extended = FlagsMetadataFlags2::LayingDown | FlagsMetadataFlags2::Sleeping |
                              FlagsMetadataFlags2::Crawling | FlagsMetadataFlags2::Blocking;
    upper.value.emplace<2>(static_cast<int64_t>(extended));
    sent.metadata = {lower, upper};
    auto bytes = net::Encode(sent);
    net::ReadStream stream(bytes.data(), bytes.size());
    SetEntityDataPacket received;
    EXPECT_TRUE(Read(stream, received));
    ASSERT_EQ(received.metadata.size(), 2);

    int64_t word = 0;
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    EXPECT_TRUE(net::MetadataInteger(received.metadata[0], word));
    EXPECT_EQ(static_cast<uint64_t>(word), flags);
    tracker.SetFlags(17, static_cast<uint64_t>(word));
    EXPECT_TRUE(net::MetadataInteger(received.metadata[1], word));
    EXPECT_EQ(static_cast<uint64_t>(word), extended);
    // The packet handler applies pose state separately from the raw flags.
    const auto applyExtended = [&](uint64_t bits) {
        tracker.SetFlagsExtended(17, bits);
        tracker.SetCrawling(17, (bits & FlagsMetadataFlags2::Crawling) != 0);
        tracker.SetSleeping(17, (bits & FlagsMetadataFlags2::Sleeping) != 0);
    };
    applyExtended(static_cast<uint64_t>(word));
    entity::Entity entity;
    EXPECT_TRUE(tracker.Find(17, entity));
    EXPECT_TRUE(entity.Has(flag::Swimming));
    EXPECT_TRUE(entity.Has(flag::Sneaking));
    EXPECT_TRUE(entity.Has(flag::UsingItem));
    EXPECT_TRUE(entity.Has(flag::Eating));
    EXPECT_TRUE(entity.Has(flag::LayingDown));
    EXPECT_TRUE(entity.sleeping);
    EXPECT_TRUE(entity.crawling);
    EXPECT_TRUE(entity.Has(flag::Blocking));
}

TEST(EntityState, ClearsThePoseWithTheFlags) {
    namespace flag = entity::flag;

    int64_t word = 0;
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    tracker.SetFlags(17, static_cast<uint64_t>(word));
    // The packet handler applies pose state separately from the raw flags.
    const auto applyExtended = [&](uint64_t bits) {
        tracker.SetFlagsExtended(17, bits);
        tracker.SetCrawling(17, (bits & FlagsMetadataFlags2::Crawling) != 0);
        tracker.SetSleeping(17, (bits & FlagsMetadataFlags2::Sleeping) != 0);
    };
    applyExtended(static_cast<uint64_t>(word));
    entity::Entity entity;
    applyExtended(FlagsMetadataFlags2::BlockedUsingDamagedShield);
    EXPECT_TRUE(tracker.Find(17, entity));
    EXPECT_FALSE(entity.sleeping);
    EXPECT_FALSE(entity.crawling);
    EXPECT_FALSE(entity.Has(flag::Blocking));
    EXPECT_FALSE(entity.Has(flag::LayingDown));
}

TEST(EntityState, KeepsAServerSleepWithoutTheFlag) {
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    // The packet handler applies pose state separately from the raw flags.
    const auto applyExtended = [&](uint64_t bits) {
        tracker.SetFlagsExtended(17, bits);
        tracker.SetCrawling(17, (bits & FlagsMetadataFlags2::Crawling) != 0);
        tracker.SetSleeping(17, (bits & FlagsMetadataFlags2::Sleeping) != 0);
    };
    entity::Entity entity;
    tracker.SetSleeping(17, true, true);
    applyExtended(0);
    EXPECT_TRUE(tracker.Find(17, entity));
    EXPECT_TRUE(entity.sleeping);
}

TEST(EntityState, SwingNamesTheHand) {
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    entity::Entity entity;
    tracker.SetSleeping(17, false, true);
    tracker.SetOffHand(17, "minecraft:shield");
    tracker.Swing(17);
    EXPECT_TRUE(tracker.Find(17, entity));
    EXPECT_EQ(entity.swingSerial, 1);
    EXPECT_FALSE(entity.swingOffhand.has_value());
}

TEST(EntityState, HeldItemsFollowTheDominantArm) {
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    entity::Entity entity;
    tracker.SetOffHand(17, "minecraft:shield");
    tracker.Swing(17);
    EXPECT_TRUE(tracker.Find(17, entity));
    entity.mainHandAux = 7;
    entity.offHandAux = 11;
    entity.mainHandHeadTexture = "main";
    entity.offHandHeadTexture = "off";
    const entity::HeldItemView leftMain{entity, true};
    const entity::HeldItemView rightMain{entity, false};
    EXPECT_EQ(leftMain.LeftName(), "minecraft:bow");
    EXPECT_EQ(leftMain.RightName(), "minecraft:shield");
    EXPECT_EQ(rightMain.RightName(), "minecraft:bow");
    EXPECT_EQ(rightMain.LeftName(), "minecraft:shield");
    EXPECT_EQ(leftMain.LeftAux(), 7);
    EXPECT_EQ(leftMain.LeftHeadTexture(), "main");
    EXPECT_EQ(leftMain.RightAux(), 11);
    EXPECT_EQ(leftMain.RightHeadTexture(), "off");
    EXPECT_EQ(rightMain.RightAux(), 7);
    EXPECT_EQ(rightMain.RightHeadTexture(), "main");
    EXPECT_EQ(rightMain.LeftAux(), 11);
    EXPECT_EQ(rightMain.LeftHeadTexture(), "off");
}

TEST(EntityState, LaterSwingsReplaceTheHand) {
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    entity::Entity entity;
    tracker.Swing(17);
    tracker.Swing(17, true);
    EXPECT_TRUE(tracker.Find(17, entity));
    EXPECT_EQ(entity.swingSerial, 2);
    EXPECT_EQ(entity.swingOffhand, true);
    tracker.Swing(17, false);
    EXPECT_TRUE(tracker.Find(17, entity));
    EXPECT_EQ(entity.swingSerial, 3);
    EXPECT_EQ(entity.swingOffhand, false);
}

TEST(EntityState, GroundedItemsKeepTheirCorrectedHeight) {
    entity::EntityTracker tracker;
    entity::Entity entity;
    // A grounded TNT sample can be slightly embedded in a slab/floor;
    // rotation-only and horizontal-only updates must retain the corrected Y.
    tracker.SetItemCollider([](double, double minY, double, double, double, double) {
        return minY < 1.0;
    });
    tracker.AddEntity(42, 42, "minecraft:tnt", {0, 0.8, 0}, 0, 0, 0, 0, 1, 0, 0, 0);
    EXPECT_TRUE(tracker.Find(42, entity));
    EXPECT_GE(entity.pos.y, 1.0);
    EXPECT_GE(entity.prevPos.y, 1.0);
    tracker.Move(42, {0, 0.7, 0}, 0, 0, 0, true);
    EXPECT_TRUE(tracker.Find(42, entity));
    EXPECT_GE(entity.pos.y, 1.0);
    const float turn = 45.0f;
    tracker.MoveDelta(42, nullptr, nullptr, nullptr, nullptr, &turn, nullptr, true);
    EXPECT_TRUE(tracker.Find(42, entity));
    EXPECT_GE(entity.pos.y, 1.0);
    EXPECT_GE(entity.prevPos.y, 1.0);
    const double nextX = 0.2;
    tracker.MoveDelta(42, &nextX, nullptr, nullptr, nullptr, nullptr, nullptr, true);
    EXPECT_TRUE(tracker.Find(42, entity));
    EXPECT_GE(entity.pos.y, 1.0);
    EXPECT_GE(entity.prevPos.y, 1.0);
}

TEST(EntityState, RejectsMetadataThatIsNotAnInteger) {
    int64_t word = 0;
    MetadataDictionaryEntry invalid;
    invalid.value.emplace<3>(1.0f);
    EXPECT_FALSE(net::MetadataInteger(invalid, word));
}
