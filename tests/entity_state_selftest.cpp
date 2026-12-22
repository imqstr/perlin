#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/entity/HeldItemView.hpp"
#include "network/bedrock/EntityMetadata.hpp"
#include "network/Stream.hpp"
#include "protocol/Packets.hpp"
#include <bit>
#include <iostream>
using namespace perlin;
using namespace perlin::proto;
int failures = 0;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::cerr << __LINE__ << ": " #x "\n";                                                           \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)
int main() {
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
    CHECK(Read(stream, received));
    CHECK(received.metadata.size() == 2);
    if (failures)
        return 1;
    int64_t word = 0;
    entity::EntityTracker tracker;
    tracker.AddPlayer(17, 17, "test", "Test", {}, 0, 0, 0, 0, "minecraft:bow");
    CHECK(net::MetadataInteger(received.metadata[0], word));
    CHECK(static_cast<uint64_t>(word) == flags);
    tracker.SetFlags(17, static_cast<uint64_t>(word));
    CHECK(net::MetadataInteger(received.metadata[1], word));
    CHECK(static_cast<uint64_t>(word) == extended);
    // The packet handler applies pose state separately from the raw flags.
    const auto applyExtended = [&](uint64_t bits) {
        tracker.SetFlagsExtended(17, bits);
        tracker.SetCrawling(17, (bits & FlagsMetadataFlags2::Crawling) != 0);
        tracker.SetSleeping(17, (bits & FlagsMetadataFlags2::Sleeping) != 0);
    };
    applyExtended(static_cast<uint64_t>(word));
    entity::Entity entity;
    CHECK(tracker.Find(17, entity));
    CHECK(entity.Has(flag::Swimming) && entity.Has(flag::Sneaking) && entity.Has(flag::UsingItem));
    CHECK(entity.Has(flag::Eating) && entity.Has(flag::LayingDown) && entity.sleeping && entity.crawling &&
          entity.Has(flag::Blocking));
    applyExtended(FlagsMetadataFlags2::BlockedUsingDamagedShield);
    CHECK(tracker.Find(17, entity));
    CHECK(!entity.sleeping && !entity.crawling && !entity.Has(flag::Blocking) &&
          !entity.Has(flag::LayingDown));
    tracker.SetSleeping(17, true, true);
    applyExtended(0);
    CHECK(tracker.Find(17, entity));
    CHECK(entity.sleeping);
    tracker.SetSleeping(17, false, true);
    tracker.SetOffHand(17, "minecraft:shield");
    tracker.Swing(17);
    CHECK(tracker.Find(17, entity));
    CHECK(entity.swingSerial == 1 && !entity.swingOffhand.has_value());
    entity.mainHandAux = 7;
    entity.offHandAux = 11;
    entity.mainHandHeadTexture = "main";
    entity.offHandHeadTexture = "off";
    const entity::HeldItemView leftMain{entity, true};
    const entity::HeldItemView rightMain{entity, false};
    CHECK(leftMain.LeftName() == "minecraft:bow" && leftMain.RightName() == "minecraft:shield");
    CHECK(rightMain.RightName() == "minecraft:bow" && rightMain.LeftName() == "minecraft:shield");
    CHECK(leftMain.LeftAux() == 7 && leftMain.LeftHeadTexture() == "main");
    CHECK(leftMain.RightAux() == 11 && leftMain.RightHeadTexture() == "off");
    CHECK(rightMain.RightAux() == 7 && rightMain.RightHeadTexture() == "main");
    CHECK(rightMain.LeftAux() == 11 && rightMain.LeftHeadTexture() == "off");
    tracker.Swing(17, true);
    CHECK(tracker.Find(17, entity));
    CHECK(entity.swingSerial == 2 && entity.swingOffhand == true);
    tracker.Swing(17, false);
    CHECK(tracker.Find(17, entity));
    CHECK(entity.swingSerial == 3 && entity.swingOffhand == false);
    // A grounded TNT sample can be slightly embedded in a slab/floor;
    // rotation-only and horizontal-only updates must retain the corrected Y.
    tracker.SetItemCollider([](double, double minY, double, double, double, double) {
        return minY < 1.0;
    });
    tracker.AddEntity(42, 42, "minecraft:tnt", {0, 0.8, 0}, 0, 0, 0, 0, 1, 0, 0, 0);
    CHECK(tracker.Find(42, entity) && entity.pos.y >= 1.0 && entity.prevPos.y >= 1.0);
    tracker.Move(42, {0, 0.7, 0}, 0, 0, 0, true);
    CHECK(tracker.Find(42, entity) && entity.pos.y >= 1.0);
    const float turn = 45.0f;
    tracker.MoveDelta(42, nullptr, nullptr, nullptr, nullptr, &turn, nullptr, true);
    CHECK(tracker.Find(42, entity) && entity.pos.y >= 1.0 && entity.prevPos.y >= 1.0);
    const double nextX = 0.2;
    tracker.MoveDelta(42, &nextX, nullptr, nullptr, nullptr, nullptr, nullptr, true);
    CHECK(tracker.Find(42, entity) && entity.pos.y >= 1.0 && entity.prevPos.y >= 1.0);
    MetadataDictionaryEntry invalid;
    invalid.value.emplace<3>(1.0f);
    CHECK(!net::MetadataInteger(invalid, word));
    std::cout << (failures ? "FAIL" : "PASS")
              << " entity state: exact metadata words, pose flags, dominant arm and swing hand\n";
    return failures ? 1 : 0;
}
