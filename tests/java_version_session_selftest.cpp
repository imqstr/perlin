#include "client/systems/multiplayer/java/1.8.9/Session.hpp"
#include "client/systems/multiplayer/java/1.12.2/Session.hpp"
#include "client/systems/multiplayer/java/1.20.1/Session.hpp"
#include "network/java/1.12.2/Java1122SessionWire.hpp"
#include <cstdlib>
#include <iostream>
using namespace perlin::java;
namespace sessions = perlin::java::session;
unsigned checks = 0;
void Check(bool value, const char* msg) {
    ++checks;
    if (!value) {
        std::cerr << "FAIL: " << msg << '\n';
        std::exit(1);
    }
}
Reader In(const Writer& writer) {
    return Reader{writer.bytes};
}

void TestSharedActions(const sessions::Session& legacy, const sessions::Session& middle,
                       const sessions::Session& latest) {
    Writer settings;
    settings.String("en");
    settings.U8(8);
    settings.U8(0);
    settings.U8(1);
    settings.U8(0x7f);
    const Bytes shared{2, 'e', 'n', 8, 0, 1, 0x7f};
    Check(legacy.EncodeShared(0x15, settings)->body.bytes == shared, "1.8.9 client settings");
    Bytes expected = shared;
    expected.push_back(1);
    Check(middle.EncodeShared(0x15, settings)->body.bytes == expected, "1.12.2 settings name the main hand");
    expected.insert(expected.end(), {0, 1});
    const auto modern = latest.EncodeShared(0x15, settings);
    Check(modern->id == 0x08 && modern->body.bytes == expected,
          "1.20.1 settings add text filtering and the server listing");

    Writer pack;
    pack.String("ab");
    pack.Var(3);
    Check(legacy.EncodeShared(0x19, pack)->body.bytes == Bytes{2, 'a', 'b', 3},
          "1.8.9 pack reply has a hash");
    Check(middle.EncodeShared(0x19, pack)->body.bytes == Bytes{3}, "1.12.2 pack reply has no hash");
    const auto reply = latest.EncodeShared(0x19, pack);
    Check(reply->id == 0x24 && reply->body.bytes == Bytes{3}, "1.20.1 pack reply has no hash");

    const std::array<int, 3> origin{};
    const auto oldText = legacy.EncodeCompletion(9, "/a", origin);
    const auto middleText = middle.EncodeCompletion(9, "/a", std::nullopt);
    const auto newText = latest.EncodeCompletion(9, "/a", origin);
    Check(oldText.id == 0x14 && oldText.body.bytes == Bytes{2, '/', 'a', 1, 0, 0, 0, 0, 0, 0, 0, 0},
          "1.8.9 completion sends the block");
    Check(middleText.id == 0x01 && middleText.body.bytes == Bytes{2, '/', 'a', 0, 0},
          "1.12.2 completion adds the command flag");
    Check(newText.id == 0x09 && newText.body.bytes == Bytes{9, 2, '/', 'a'},
          "1.20.1 completion sends the request number");

    Check(!legacy.EncodeSign({0, 64, 0, false, "a"}) && !middle.EncodeSign({0, 64, 0, false, "a"}),
          "only 1.20.1 writes the back of a sign");
    BookState book;
    Check(!legacy.EncodeBook(book, 0, false, "Steve") && !middle.EncodeBook(book, 0, false, "Steve") &&
              !latest.EncodeBook(book, 0, false, "Steve"),
          "an unchanged book is not sent");
}

void TestProtocolRules() {
    Writer body;
    for (int axis = 0; axis < 3; ++axis)
        body.U32(48);
    Reader fixed = In(body);
    Check(protocol189.position(fixed) == std::array<double, 3>{1.5, 1.5, 1.5}, "1.8.9 positions are 1/32");
    body = {};
    for (int axis = 0; axis < 3; ++axis)
        body.F64(1.5);
    Reader exact = In(body);
    Check(protocol1201.position(exact) == std::array<double, 3>{1.5, 1.5, 1.5},
          "1.20.1 positions are doubles");

    const auto equipment = [](const LegacyPackets& packets, const Writer& slot) {
        Reader in{slot.bytes};
        return packets.equipmentSlot(in);
    };
    Writer first, minusOne;
    first.U16(1);
    minusOne.U16(0xffff);
    Check(equipment(*protocol189.legacy, first) == 2, "slot 1 of 1.8.9 is the feet");
    Check(equipment(*protocol189.legacy, minusOne) < 0, "a negative slot is not the main hand");
    Writer second;
    second.Var(1);
    Check(equipment(*protocol1122.legacy, second) == 1, "slot 1 of 1.12.2 is the off hand");
    Check(!protocol1201.legacy, "1.20.1 has its own spawn packets");

    Check(protocol189.legacy->mobType(31).empty() && protocol1122.legacy->mobType(31) == "minecraft:donkey" &&
              protocol1122.legacy->mobType(50) == "minecraft:creeper",
          "1.12.2 adds actors to the numbers of 1.8.9");
    Check(protocol189.titles[2] == TitleAction::Times && protocol1122.titles[2] == TitleAction::ActionBar &&
              protocol1122.titles[3] == TitleAction::Times,
          "1.12.2 inserts the action bar");
    Check(protocol189.blastCell(-0.5) == 0 && protocol1201.blastCell(-0.5) == -1, "explosion origin cell");
    Check(protocol189.window("minecraft:brewing_stand", 4)->slots == 4 &&
              protocol1122.window("minecraft:brewing_stand", 5)->slots == 5 &&
              protocol1201.window("minecraft:stonecutter", 2)->kind == WindowKind::Stonecutter,
          "window layouts");

    Inventory old, middle, latest;
    protocol189.prepareInventory(old);
    protocol1122.prepareInventory(middle);
    protocol1201.prepareInventory(latest);
    Check(!old.hasOffhand && middle.hasOffhand && latest.hasOffhand && latest.shieldId != middle.shieldId,
          "off hand and shield id");

    Writer contents;
    contents.U8(0);
    contents.Var(7);
    contents.Var(2);
    for (int slot = 0; slot < 3; ++slot)
        contents.U8(0);
    WindowContents update;
    Reader player = In(contents);
    Check(!protocol1201.readContents(player, update), "the 1.20.1 player container has 46 slots");
    contents.bytes[0] = 3;
    update = {};
    Reader chest = In(contents);
    Check(protocol1201.readContents(chest, update) && update.revision == 7 && update.slots.size() == 2 &&
              update.cursor,
          "1.20.1 contents carry a revision and the cursor");
    contents = {};
    contents.U8(0);
    contents.U16(1);
    contents.U16(0xffff);
    update = {};
    Reader partial = In(contents);
    Check(protocol189.readContents(partial, update) && update.slots.size() == 1 && !update.cursor,
          "1.8.9 contents may be shorter than the player container");
}

int main() {
    auto latest = sessions::Create(Version::Release1201);
    Check(latest && latest->Protocol() == Version::Release1201, "1.20.1 session");
    Check(RegisteredPlay(Version::Release1201, 110, true) && !RegisteredPlay(Version::Release1201, 111, true),
          "1.20.1 clientbound registration count");
    Check(RegisteredPlay(Version::Release1201, 50, false) && !RegisteredPlay(Version::Release1201, 51, false),
          "1.20.1 serverbound registration count");

    Writer button;
    button.U8(7);
    button.U8(2);
    const auto menu = latest->EncodeShared(0x11, button);
    Check(menu && menu->id == 0x0a && menu->body.bytes == Bytes{7, 2}, "1.20.1 menu button");

    const auto edit = sessions::v1201::EncodeBookEdit(2, {"A", ""}, std::nullopt);
    Check(edit.id == 0x0e && edit.body.bytes == Bytes{2, 2, 1, 'A', 0, 0}, "1.20.1 edit without title");

    const auto publish = sessions::v1201::EncodeBookEdit(8, {"B"}, "T");
    Check(publish.id == 0x0e && publish.body.bytes == Bytes{8, 1, 1, 'B', 1, 1, 'T'},
          "1.20.1 signing includes title");

    const auto sign = latest->EncodeSign({0, 0, 0, false, "A\nB"});
    Check(sign && sign->id == 0x2e &&
              sign->body.bytes == Bytes{0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 'A', 1, 'B', 0, 0},
          "1.20.1 back of sign pads missing lines");
    const std::string longLine(385, 'x');
    Check(!latest->EncodeSign({0, 0, 0, true, longLine}),
          "1.20.1 rejects an oversized sign line before sending");

    Writer glide;
    glide.Var(150);
    glide.Var(8);
    glide.Var(0);
    const auto startGliding = latest->EncodeShared(0x0b, glide);
    Check(startGliding && startGliding->id == 0x1e && startGliding->body.bytes == Bytes{0x96, 1, 8, 0},
          "1.20.1 fall flying uses the shared player command");

    auto legacy = sessions::Create(Version::Release189);
    auto modern = sessions::Create(Version::Release1122);
    Check(dynamic_cast<sessions::v189::Session*>(legacy.get()) != nullptr, "1.8.9 factory");
    Check(dynamic_cast<sessions::v1122::Session*>(modern.get()) != nullptr, "1.12.2 factory");
    Check(!sessions::Create(static_cast<Version>(999)), "unsupported protocol");
    Check(legacy->Protocol() == Version::Release189 && modern->Protocol() == Version::Release1122,
          "versions");
    Check(legacy->IncomingHandler(0x08) == 0x08 && modern->IncomingHandler(0x2f) == 0x08, "teleport routing");
    Check(!legacy->EncodeShared(999, {}) && !modern->EncodeShared(999, {}), "unregistered outgoing packets");
    Check(!legacy->Transport() && !modern->Transport(), "connection not constructed before open");
    const auto legacyInteract = legacy->EncodeInteract(150, true, std::nullopt);
    const auto modernInteract = modern->EncodeInteract(150, true, std::nullopt);
    Check(legacyInteract.id == 0x02 && legacyInteract.body.bytes == Bytes{0x96, 1, 0},
          "legacy interaction omits hand");
    Check(modernInteract.id == 0x0a && modernInteract.body.bytes == Bytes{0x96, 1, 0, 1},
          "modern offhand interaction");
    const std::array<float, 3> point{0.5f, 0, 1};
    const auto legacyAt = legacy->EncodeInteract(42, false, point);
    const auto modernAt = modern->EncodeInteract(42, false, point);
    Bytes coordinates{42, 2, 0x3f, 0, 0, 0, 0, 0, 0, 0, 0x3f, 0x80, 0, 0};
    Check(legacyAt.body.bytes == coordinates, "legacy hit coordinates");
    coordinates.push_back(0);
    Check(modernAt.body.bytes == coordinates, "modern hand follows hit coordinates");
    const auto legacySwing = legacy->EncodeSwing(true);
    const auto modernSwing = modern->EncodeSwing(true);
    Check(legacySwing.id == 0x0a && legacySwing.body.bytes.empty(), "legacy swing has no body");
    Check(modernSwing.id == 0x1d && modernSwing.body.bytes == Bytes{1}, "modern swing uses offhand");
    const auto latestInteract = latest->EncodeInteract(150, true, std::nullopt, true);
    Check(latestInteract.id == 0x10 && latestInteract.body.bytes == Bytes{0x96, 1, 0, 1, 1},
          "1.20.1 offhand interaction includes sneaking");
    const auto latestAt = latest->EncodeInteract(42, false, point, false);
    coordinates.push_back(0);
    Check(latestAt.id == 0x10 && latestAt.body.bytes == coordinates,
          "1.20.1 hand and sneaking follow hit coordinates");
    const auto latestMain = latest->EncodeSwing(false);
    const auto latestOff = latest->EncodeSwing(true);
    Check(latestMain.id == 0x2f && latestMain.body.bytes == Bytes{0} && latestOff.id == 0x2f &&
              latestOff.body.bytes == Bytes{1},
          "1.20.1 swing distinguishes hands");

    const auto legacyAir = sessions::v189::EncodeUse(std::nullopt, {});
    const auto modernAir = sessions::v1122::EncodeUse(std::nullopt, true);
    Bytes air(11, 0xff);
    air.insert(air.end(), 3, 0);
    Check(legacyAir.id == 8 && legacyAir.body.bytes == air,
          "legacy air use includes sentinel and empty slot");
    Check(modernAir.id == 0x20 && modernAir.body.bytes == Bytes{1}, "modern air use has only the hand");
    const sessions::BlockHit hit{0, 0, 0, 3, point};
    const sessions::BlockHit belowZero{-1, -64, 1, 3, point};
    const auto latestBlock = sessions::v1201::EncodeUse(belowZero, true, 150);
    const Bytes placement{1, 0xff, 0xff, 0xff, 0xc0, 0,    0,    0x1f, 0xc0, 3, 0x3f, 0, 0,
                          0, 0,    0,    0,    0,    0x3f, 0x80, 0,    0,    0, 0x96, 1};
    Check(latestBlock.id == 0x31 && latestBlock.body.bytes == placement,
          "1.20.1 offhand placement below zero with a two-byte sequence");

    const auto legacyBlock = sessions::v189::EncodeUse(hit, Slot{5, 1, 2, {}});
    const auto modernBlock = sessions::v1122::EncodeUse(hit, true);
    Check(legacyBlock.id == 8 &&
              legacyBlock.body.bytes == Bytes{0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 5, 1, 0, 2, 0, 8, 0, 16},
          "legacy placement includes item and fractional bytes");
    Check(modernBlock.id == 0x1f && modernBlock.body.bytes == Bytes{0, 0, 0, 0, 0, 0, 0, 0,    3,    1, 0x3f,
                                                                    0, 0, 0, 0, 0, 0, 0, 0x3f, 0x80, 0, 0},
          "modern placement includes hand and floats");
    std::vector<sessions::Packet> packets;
    auto emit = [&](const sessions::Packet& p) {
        packets.push_back(p);
        return true;
    };
    auto fail = [](const sessions::Packet&) {
        return false;
    };
    bool emitted = false;
    Writer correctionBody;
    correctionBody.Raw(Bytes(33));
    correctionBody.Var(301);
    Reader correctionInput{correctionBody.bytes};
    sessions::Correction latestCorrection;
    Check(latest->ReadCorrection(correctionInput, {}, latestCorrection) &&
              latest->EmitCorrection(latestCorrection, emit),
          "1.20.1 correction");
    Check(packets.size() == 2 && packets[0].id == 0 && packets[0].body.bytes == Bytes{0xad, 0x02} &&
              packets[1].id == 0x15 && packets[1].body.bytes == Bytes(33),
          "1.20.1 confirmation and pose");
    packets.clear();

    Writer relative;
    relative.Raw(Bytes(24));
    relative.F32(90);
    relative.F32(-10);
    relative.U8(24);
    relative.Var(302);
    Reader relativeInput{relative.bytes};
    PositionLook previous;
    previous.yaw = 350;
    previous.pitch = 15;
    Check(latest->ReadCorrection(relativeInput, previous, latestCorrection) &&
              latestCorrection.pose.yaw == 440 && latestCorrection.pose.pitch == 5,
          "1.20.1 relative correction retains full turns");

    Check(!latest->EmitMovement(previous, true, fail, emitted) && latest->ReportedYaw() == 0,
          "1.20.1 failed send preserves the previous pose");
    Check(latest->EmitMovement(previous, true, emit, emitted) && emitted && packets.back().id == 0x16,
          "1.20.1 rotation retry");
    packets.clear();

    PositionLook pose{};
    for (int i = 0; i < 20; ++i)
        Check(legacy->EmitMovement(pose, false, emit, emitted) && emitted && packets.back().id == 3,
              "legacy tick ground packet");
    Check(legacy->EmitMovement(pose, false, emit, emitted) && packets.back().id == 4,
          "legacy position refresh");
    packets.clear();
    for (int i = 0; i < 19; ++i)
        Check(modern->EmitMovement(pose, false, emit, emitted) && !emitted, "modern stationary suppression");
    Check(packets.empty(), "no stationary packets");
    Check(!modern->EmitMovement(pose, false, fail, emitted) && !emitted, "failed modern refresh");
    Check(modern->EmitMovement(pose, false, emit, emitted) && emitted && packets.back().id == 0x0d,
          "retry refresh without lost history");
    pose.yaw = 45;
    Check(!modern->EmitMovement(pose, false, fail, emitted) && modern->ReportedYaw() == 0, "rollback yaw");
    Check(modern->EmitMovement(pose, false, emit, emitted) && modern->ReportedYaw() == 45 &&
              packets.back().id == 0x0f,
          "modern look");
    Check(legacy->ReportedYaw() == 0, "independent version history");
    modern->ResetMovement();
    Check(modern->ReportedYaw() == 0, "reset movement state");
    Writer w;
    for (double n : {1., 64., -2.})
        w.F64(n);
    w.F32(90);
    w.F32(10);
    w.U8(0);
    Reader r{w.bytes};
    sessions::Correction correction;
    Check(legacy->ReadCorrection(r, {}, correction) && correction.pose.position[1] == 64,
          "legacy correction");
    packets.clear();
    Check(legacy->EmitCorrection(correction, emit) && packets.size() == 1 && packets[0].id == 6,
          "legacy correction reply");
    w.Var(17);
    Reader modernRead{w.bytes};
    Check(modern->ReadCorrection(modernRead, {}, correction) && correction.confirmation == 17,
          "modern correction");
    packets.clear();
    Check(modern->EmitCorrection(correction, emit) && packets.size() == 2 && packets[0].id == 0 &&
              packets[0].body.bytes == Bytes{17} && packets[1].id == 0x0e,
          "modern confirm before move");
    w = {};
    w.U8(0);
    w.Var(0);
    w.U8(0x90);
    w.U8(6);
    w.Var(0);
    w.U8(3);
    w.U8(255);
    Reader meta{w.bytes};
    std::vector<ActorField> result;
    Check(modern->ReadMetadata(meta, {"minecraft:player", true, true}, result) && result.size() == 2,
          "metadata conversion");
    Check(result[0].integer == Gliding && !(result[0].sent & UsingItem),
          "elytra flag preserved independently of active hand");
    Check(result[1].kind == ActorFieldKind::ActiveHand && result[1].integer == 3, "offhand active flag");

    w = {};
    w.U8(0);
    w.U8(0x18);
    w.U8(12);
    w.U8(0xff);
    w.U8(127);
    Reader pig{w.bytes};
    Check(legacy->ReadMetadata(pig, {"minecraft:pig", false, true}, result) && result.size() == 2 &&
              result[0].integer == (Sprinting | UsingItem) && result[1].kind == ActorFieldKind::Baby &&
              result[1].integer == 1,
          "1.8.9 item use is a flag and a baby has a negative age");
    auto interaction = v1122::InteractEntity(300, v1122::Hand::Off);
    Check(interaction.id == v1122::Serverbound::UseEntity &&
              interaction.body.bytes == Bytes({0xac, 0x02, 0, 1}),
          "offhand entity interaction");
    interaction = v1122::InteractEntity(7, v1122::Hand::Off, std::array<float, 3>{1, 2, 3});
    Reader at{interaction.body.bytes};
    Check(at.Var() == 7 && at.Var() == 2 && at.F32() == 1 && at.F32() == 2 && at.F32() == 3 &&
              at.Var() == 1 && v1122::Complete(at),
          "interact-at hand follows vector");

    w = {};
    w.Raw(Bytes(24));
    w.F32(450);
    w.F32(10);
    w.U8(0);
    Reader turned{w.bytes};
    Check(legacy->ReadCorrection(turned, {}, correction) && correction.pose.yaw == 90,
          "1.8.9 correction drops full turns");

    TestSharedActions(*legacy, *modern, *latest);
    TestProtocolRules();
    std::cout << "java_version_session_selftest: " << checks << " checks passed\n";
}
