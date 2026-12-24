#include "network/bedrock/PacketDispatcher.hpp"
#include "network/Uuid.hpp"
#include "protocol/Packets.hpp"
#include "protocol/v944/Types.hpp"
#include "data/protogen_switch_fixture.inc"

#include <gtest/gtest.h>
#include <cstdio>
#include <string>

namespace perlin::proto2259 {
    int RoundTripAll(std::string& failed, int& skipped);
}

using namespace perlin;
using namespace perlin::proto;

namespace {
    static_assert(FlagsMetadataFlags2::LayingDown == (uint64_t{1} << 0));
    static_assert(FlagsMetadataFlags2::InScaffolding == (uint64_t{1} << 5));
    static_assert(FlagsMetadataFlags2::OverScaffolding == (uint64_t{1} << 6));
    static_assert(FlagsMetadataFlags2::FallThroughScaffolding == (uint64_t{1} << 7));
    static_assert(FlagsMetadataFlags2::Sleeping == (uint64_t{1} << 12));
    static_assert(FlagsMetadataFlags2::PushTowardsClosestSpace == (uint64_t{1} << 45));

    template <class P> static bool Decode(const std::vector<uint8_t>& body, P& packet) {
        net::ReadStream stream(body.data(), body.size());
        return Read(stream, packet);
    }
}

TEST(Packet, ItemStackRequestsKeepTheirSwitch) {
    using Legacy = proto944::TransactionLegacy;
    Legacy value;
    std::vector<uint8_t> encoded;
    EXPECT_TRUE(net::EncodeChecked(value, encoded));
    EXPECT_EQ(encoded, std::vector<uint8_t>{0x00});

    value.legacyTransactions.emplace();
    value.legacyTransactions->push_back({7, {{3}, {4}}});
    EXPECT_TRUE(net::EncodeChecked(value, encoded));
    EXPECT_EQ(encoded, std::vector<uint8_t>{0x00});
    const std::vector<uint8_t> zeroWithNextField{0x00, 0xA5};
    net::ReadStream zero(zeroWithNextField.data(), zeroWithNextField.size());
    EXPECT_TRUE(proto944::Read(zero, value));
    EXPECT_EQ(zero.remaining(), 1);
    EXPECT_EQ(*zero.position(), 0xA5);
    EXPECT_EQ(value.legacyRequestId, 0);
    EXPECT_FALSE(value.legacyTransactions);

    value.legacyRequestId = 1;
    value.legacyTransactions.reset();
    EXPECT_FALSE(net::EncodeChecked(value, encoded));
    value.legacyTransactions.emplace();
    EXPECT_TRUE(net::EncodeChecked(value, encoded));
    EXPECT_EQ(encoded, (std::vector<uint8_t>{0x02, 0x00}));
    Legacy empty;
    net::ReadStream emptyInput(encoded.data(), encoded.size());
    EXPECT_TRUE(proto944::Read(emptyInput, empty));
    EXPECT_EQ(emptyInput.remaining(), 0);
    EXPECT_EQ(empty.legacyRequestId, 1);
    ASSERT_TRUE(empty.legacyTransactions);
    EXPECT_TRUE(empty.legacyTransactions->empty());

    const std::vector<uint8_t> nested{0x01, 0x02, 0x07, 0x02, 0x03, 0x04, 0x09, 0x01, 0x0B};
    Legacy decoded;
    net::ReadStream input(nested.data(), nested.size());
    EXPECT_TRUE(proto944::Read(input, decoded));
    EXPECT_EQ(input.remaining(), 0);
    EXPECT_EQ(decoded.legacyRequestId, -1);
    ASSERT_TRUE(decoded.legacyTransactions);
    EXPECT_EQ(decoded.legacyTransactions->size(), 2);
    if (decoded.legacyTransactions && decoded.legacyTransactions->size() == 2) {
        const auto& first = (*decoded.legacyTransactions)[0];
        const auto& second = (*decoded.legacyTransactions)[1];
        EXPECT_EQ(first.containerId, 7);
        ASSERT_EQ(first.changedSlots.size(), 2);
        EXPECT_EQ(first.changedSlots[0].slotId, 3);
        EXPECT_EQ(first.changedSlots[1].slotId, 4);
        EXPECT_EQ(second.containerId, 9);
        ASSERT_EQ(second.changedSlots.size(), 1);
        EXPECT_EQ(second.changedSlots[0].slotId, 11);
    }
    EXPECT_TRUE(net::EncodeChecked(decoded, encoded));
    EXPECT_EQ(encoded, nested);
    const std::vector<uint8_t> truncated{0x02};
    net::ReadStream missing(truncated.data(), truncated.size());
    EXPECT_FALSE(proto944::Read(missing, decoded));
}

TEST(Packet, SharedDefaultCasesDecode) {
    using Switch = switch_fixture::SharedDefaultSwitch;
    Switch value;
    value.tail = 0xA5;
    std::vector<uint8_t> encoded;
    for (const uint8_t selector : {0, 4}) {
        value.selector = selector;
        value.payload.emplace<2>(0xBEEF);
        EXPECT_TRUE(net::EncodeChecked(value, encoded));
        EXPECT_EQ(encoded, (std::vector<uint8_t>{selector, 0xA5}));
        const std::vector<uint8_t> literal{selector, 0xA5};
        net::ReadStream input(literal.data(), literal.size());
        EXPECT_TRUE(switch_fixture::Read(input, value));
        EXPECT_EQ(input.remaining(), 0);
        EXPECT_EQ(value.selector, selector);
        EXPECT_EQ(value.payload.index(), 0);
        EXPECT_EQ(value.tail, 0xA5);
    }
    for (const uint8_t selector : {1, 2, 9}) {
        value.selector = selector;
        value.payload.emplace<1>(switch_fixture::SharedPayload{0x33, {0x44, 0x55}});
        const std::vector<uint8_t> literal{selector, 0x33, 0x02, 0x44, 0x55, 0xA5};
        EXPECT_TRUE(net::EncodeChecked(value, encoded));
        EXPECT_EQ(encoded, literal);
        Switch decoded;
        net::ReadStream input(literal.data(), literal.size());
        EXPECT_TRUE(switch_fixture::Read(input, decoded));
        EXPECT_EQ(input.remaining(), 0);
        EXPECT_EQ(decoded.selector, selector);
        EXPECT_EQ(decoded.payload.index(), 1);
        EXPECT_EQ(decoded.tail, 0xA5);
        if (const auto* payload = std::get_if<1>(&decoded.payload)) {
            EXPECT_EQ(payload->tag, 0x33);
            EXPECT_EQ(payload->bytes, std::vector<uint8_t>({0x44, 0x55}));
        }
    }
    value.selector = 3;
    value.payload.emplace<2>(0xBEEF);
    EXPECT_TRUE(net::EncodeChecked(value, encoded));
    EXPECT_EQ(encoded, (std::vector<uint8_t>{0x03, 0xEF, 0xBE, 0xA5}));
    Switch word;
    const std::vector<uint8_t> wordLiteral{0x03, 0xEF, 0xBE, 0xA5};
    net::ReadStream wordInput(wordLiteral.data(), wordLiteral.size());
    EXPECT_TRUE(switch_fixture::Read(wordInput, word));
    EXPECT_EQ(wordInput.remaining(), 0);
    EXPECT_EQ(word.payload.index(), 2);
    EXPECT_EQ(std::get<2>(word.payload), 0xBEEF);
    EXPECT_EQ(word.tail, 0xA5);
    value.selector = 9;
    EXPECT_FALSE(net::EncodeChecked(value, encoded));
    value.payload.emplace<0>();
    EXPECT_FALSE(net::EncodeChecked(value, encoded));
    const std::vector<uint8_t> truncated{0x09, 0x33, 0x02, 0x44};
    net::ReadStream missing(truncated.data(), truncated.size());
    EXPECT_FALSE(switch_fixture::Read(missing, value));

    switch_fixture::VoidDefaultSwitch absent;
    absent.selector = 9;
    absent.payload = 0x99;
    absent.tail = 0xA5;
    EXPECT_TRUE(net::EncodeChecked(absent, encoded));
    EXPECT_EQ(encoded, (std::vector<uint8_t>{0x09, 0xA5}));
    const std::vector<uint8_t> absentLiteral{0x09, 0xA5};
    net::ReadStream absentInput(absentLiteral.data(), absentLiteral.size());
    EXPECT_TRUE(switch_fixture::Read(absentInput, absent));
    EXPECT_EQ(absentInput.remaining(), 0);
    EXPECT_FALSE(absent.payload);
    EXPECT_EQ(absent.tail, 0xA5);
    absent.selector = 1;
    EXPECT_FALSE(net::EncodeChecked(absent, encoded));
}

TEST(Packet, Time) {
    SetTimePacket p;
    p.time = -5000;
    const std::vector<uint8_t> body = net::Encode(p);
    EXPECT_EQ(body, (std::vector<uint8_t>{0x8F, 0x4E}));
    SetTimePacket q;
    EXPECT_TRUE(Decode(body, q));
    EXPECT_EQ(q.time, -5000);
}

TEST(Packet, CommandRequest) {
    CommandRequestPacket p;
    p.command = "/time query daytime";
    p.origin.uuid = net::RandomUuidV4();
    p.origin.type = "player";
    p.version = "52";
    const std::vector<uint8_t> body = net::Encode(p);
    ASSERT_EQ(body.size(), 1 + p.command.size() + (1 + 6) + 16 + 1 + 8 + 1 + (1 + 2));
    EXPECT_EQ(body[0], p.command.size());
    EXPECT_EQ(body[1 + p.command.size()], 6);
    EXPECT_EQ(body.back(), '2');
    CommandRequestPacket q;
    EXPECT_TRUE(Decode(body, q));
    EXPECT_EQ(q.command, p.command);
    EXPECT_EQ(q.origin.uuid, p.origin.uuid);
    EXPECT_EQ(q.version, "52");
    EXPECT_FALSE(q.internal);
    EXPECT_EQ(q.origin.type, "player");
    EXPECT_EQ(q.origin.playerEntityId, 0);

    p.origin.type = "test";
    p.origin.playerEntityId = -9;
    CommandRequestPacket r;
    EXPECT_TRUE(Decode(net::Encode(p), r));
    EXPECT_EQ(r.origin.playerEntityId, -9);
    EXPECT_EQ(r.origin.type, "test");
}

TEST(Packet, PlayerAuthInput) {
    PlayerAuthInputPacket p;
    p.inputData = {InputData::Up, InputData::BlockAction};
    p.inputMode = PlayerAuthInputPacketInputMode::Mouse;
    p.interactionModel = PlayerAuthInputPacketInteractionModel::Crosshair;
    p.tick = 5;
    const auto plain = net::Encode(p);
    EXPECT_EQ(plain.size(), 4 + 4 + 12 + 8 + 4 + (1 + 2) + 1 + 1 + 1 + 8 + 1 + 12 + 5 + 8 + 12 + 8);
    PlayerAuthInputPacketBlockActionEntry e;
    e.action = Action::StartBreak;
    e.position = {1, 64, 2};
    e.face = 1;
    p.blockAction = std::vector<PlayerAuthInputPacketBlockActionEntry>{e};
    PlayerAuthInputPacket q;
    EXPECT_TRUE(Decode(net::Encode(p), q));
    ASSERT_TRUE(q.blockAction);
    EXPECT_EQ(q.blockAction->size(), 1);
    EXPECT_EQ((*q.blockAction)[0].position.y, 64);
    EXPECT_EQ(q.inputData.size(), 2);
    EXPECT_EQ(q.tick, 5);
}

TEST(Packet, Text) {
    TextPacket p;
    p.category = TextPacketCategory::Authored;
    p.type = TextPacketType::Chat;
    p.sourceName = "Steve";
    p.message = "hello";
    const std::vector<uint8_t> body = net::Encode(p);
    EXPECT_EQ(body[0], 0);
    EXPECT_EQ(body[1], 1);
    EXPECT_EQ(body[2], 1);
    TextPacket q;
    EXPECT_TRUE(Decode(body, q));
    EXPECT_EQ(q.sourceName, "Steve");
    EXPECT_EQ(q.message, "hello");

    p.category = TextPacketCategory::Parameters;
    p.type = TextPacketType::Translation;
    p.parameters = {"a", "b"};
    TextPacket r;
    EXPECT_TRUE(Decode(net::Encode(p), r));
    ASSERT_EQ(r.parameters.size(), 2);
    EXPECT_EQ(r.parameters[1], "b");
}

TEST(Packet, Abilities) {
    UpdateAbilitiesPacket p;
    p.entityUniqueId = 77;
    AbilityLayers layer;
    layer.type = AbilityLayersType::Base;
    layer.allowed = 1u << 10;
    layer.enabled = 1u << 10;
    layer.flySpeed = 0.05f;
    p.abilities.push_back(layer);
    UpdateAbilitiesPacket q;
    EXPECT_TRUE(Decode(net::Encode(p), q));
    EXPECT_EQ(q.entityUniqueId, 77);
    ASSERT_EQ(q.abilities.size(), 1);
    EXPECT_EQ(q.abilities[0].allowed, (1u << 10));
    EXPECT_EQ(q.abilities[0].flySpeed, 0.05f);
}

TEST(Packet, PlayerAction) {
    PlayerActionPacket p;
    p.runtimeEntityId = 3;
    p.position = {10, -64, -20};
    PlayerActionPacket q;
    EXPECT_TRUE(Decode(net::Encode(p), q));
    EXPECT_EQ(q.position.x, 10);
    EXPECT_EQ(static_cast<int32_t>(q.position.y), -64);
    EXPECT_EQ(q.position.z, -20);
}

TEST(Packet, MovePlayer) {
    const std::vector<uint8_t> wire{0xa8, 0xf8, 0xd8, 0xbd, 0xfe, 0xa8, 0xca, 0x6d, 0x00, 0xc0, 0x9c, 0x44,
                                    0x71, 0x3d, 0xdb, 0x42, 0x00, 0x00, 0x63, 0x44, 0x00, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0xb4, 0x42, 0x00, 0x00, 0xb4, 0x42, 0x02, 0x00, 0x00, 0x01,
                                    0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x63};
    MovePlayerPacket captured;
    EXPECT_TRUE(Decode(wire, captured));
    EXPECT_EQ(captured.runtimeId, 61688408706530344ULL);
    EXPECT_EQ(captured.position.x, 1254.0f);
    EXPECT_TRUE(captured.teleport);
    EXPECT_EQ(captured.tick, 99);
    EXPECT_EQ(net::Encode(captured), wire);
    TakeItemEntityPacket pickup;
    pickup.itemRuntimeId = 7;
    pickup.takerRuntimeId = 61688408706530344ULL;
    const std::vector<uint8_t> pickupWire{7, 0xa8, 0xf8, 0xd8, 0xbd, 0xfe, 0xa8, 0xca, 0x6d};
    EXPECT_EQ(net::Encode(pickup), pickupWire);
    TakeItemEntityPacket received;
    EXPECT_TRUE(Decode(pickupWire, received));
    EXPECT_EQ(received.takerRuntimeId, pickup.takerRuntimeId);
    MovePlayerPacket p;
    p.mode = MovePlayerPacketMode::Teleport;
    p.teleport = MovePlayerPacketTeleport{MovePlayerPacketTeleportCause::Command, LegacyEntityType{}};
    p.tick = 99;
    MovePlayerPacket q;
    EXPECT_TRUE(Decode(net::Encode(p), q));
    ASSERT_TRUE(q.teleport);
    EXPECT_EQ(q.teleport->cause, MovePlayerPacketTeleportCause::Command);
    EXPECT_EQ(q.tick, 99);

    p.mode = MovePlayerPacketMode::Normal;
    p.teleport.reset();
    MovePlayerPacket r;
    EXPECT_TRUE(Decode(net::Encode(p), r));
    EXPECT_FALSE(r.teleport);
    EXPECT_EQ(r.tick, 99);
}

TEST(Packet, ResourcePackResponse) {
    ResourcePackClientResponsePacket p;
    p.responseStatus = ResourcePackClientResponsePacketResponseStatus::Completed;
    p.responseStatusName = "resourcepackstackfinished";
    const std::vector<uint8_t> body = net::Encode(p);
    ASSERT_EQ(body.size(), 27);
    EXPECT_EQ(body[0], 3);
    EXPECT_EQ(body[1], 25);
}

TEST(Packet, NetworkSettings) {
    RequestNetworkSettingsPacket p;
    p.clientProtocol = 2259;
    EXPECT_EQ(net::Encode(p), (std::vector<uint8_t>{0, 0, 0x08, 0xD3}));
    NetworkSettingsPacket ns;
    EXPECT_TRUE(Decode({1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}, ns));
    EXPECT_EQ(ns.compressionThreshold, 1);
    EXPECT_EQ(ns.sctpRecoveryProfile, NetworkSettingsPacketSctpRecoveryProfile::Fast);
}

TEST(Packet, DispatcherCallsEveryListener) {
    net::PacketDispatcher dispatcher;
    int calls = 0;
    int32_t seen = 0;
    dispatcher.On<SetTimePacket>([&](const SetTimePacket& p) {
        calls++;
        seen = p.time;
    });
    dispatcher.On<SetTimePacket>([&](const SetTimePacket&) {
        calls++;
    });
    SetTimePacket p;
    p.time = 12000;
    const std::vector<uint8_t> body = net::Encode(p);
    EXPECT_EQ(dispatcher.Dispatch(SetTimePacket::kId, body.data(), body.size()),
              net::PacketDispatcher::Result::Handled);
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(seen, 12000);
    EXPECT_EQ(dispatcher.Dispatch(SetTimePacket::kId, body.data(), 0),
              net::PacketDispatcher::Result::Malformed);
    EXPECT_EQ(dispatcher.Dispatch(9999, body.data(), body.size()), net::PacketDispatcher::Result::Unhandled);
    EXPECT_EQ(calls, 2);
    int partialCalls = 0;
    dispatcher.OnPartial<SetTimePacket>([&](const SetTimePacket&) {
        partialCalls++;
    });
    EXPECT_EQ(dispatcher.Dispatch(SetTimePacket::kId, body.data(), 0),
              net::PacketDispatcher::Result::Malformed);
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(partialCalls, 1);
}

TEST(Packet, MobEquipment) {
    MobEquipmentPacket air;
    air.runtimeEntityId = 1;
    air.windowId = static_cast<WindowID>(0);
    std::vector<uint8_t> body;
    EXPECT_TRUE(net::EncodeChecked(air, body));
    EXPECT_EQ(body,
              (std::vector<uint8_t>{0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}));

    MobEquipmentPacket stick;
    stick.runtimeEntityId = 1;
    stick.item.networkId = 5;
    stick.item.count = 3;
    stick.item.blockRuntimeId = 0;
    stick.slot = 2;
    stick.selectedSlot = 2;
    std::vector<uint8_t> encoded;
    EXPECT_TRUE(net::EncodeChecked(stick, encoded));
    const std::vector<uint8_t> expected{0x01, 0x05, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00,
                                        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x02, 0x00};
    EXPECT_EQ(encoded, expected);
    MobEquipmentPacket back;
    EXPECT_TRUE(Decode(encoded, back));
    EXPECT_EQ(back.item.networkId, 5);
    EXPECT_EQ(back.item.count, 3);
    EXPECT_EQ(back.slot, 2);

    stick.item.stackId = 9;
    stick.item.hasStackId = true;
    std::vector<uint8_t> withStack;
    EXPECT_TRUE(net::EncodeChecked(stick, withStack));
    MobEquipmentPacket backStack;
    EXPECT_TRUE(Decode(withStack, backStack));
    EXPECT_TRUE(backStack.item.hasStackId);
    ASSERT_TRUE(backStack.item.stackId);
    EXPECT_EQ(*backStack.item.stackId, 9);
}

TEST(Packet, EveryPacketRoundTrips) {
    std::string failed;
    int skipped = 0;
    EXPECT_EQ(RoundTripAll(failed, skipped), 0) << failed;
}

TEST(Packet, Names) {
    EXPECT_EQ(std::string(PacketName(SetTimePacket::kId)), "set_time");
    EXPECT_EQ(std::string(PacketName(LevelChunkPacket::kId)), "level_chunk");
}

TEST(Packet, Protocol944) {
    net::context::SetProtocol(944);
    ResourcePackClientResponsePacket p;
    p.responseStatus = ResourcePackClientResponsePacketResponseStatus::HaveAllPacks;
    p.responseStatusName = "downloadingfinished";
    EXPECT_EQ(net::Encode(p), (std::vector<uint8_t>{0x03, 0x00, 0x00}));
    p.responseStatus = ResourcePackClientResponsePacketResponseStatus::Completed;
    EXPECT_EQ(net::Encode(p), (std::vector<uint8_t>{0x04, 0x00, 0x00}));
    ResourcePackClientResponsePacket q;
    EXPECT_TRUE(Decode(std::vector<uint8_t>{0x03, 0x00, 0x00}, q));
    EXPECT_EQ(q.responseStatus, ResourcePackClientResponsePacketResponseStatus::HaveAllPacks);

    PlayerAuthInputPacket in;
    in.inputData = {InputData::Up, InputData::Sneaking, InputData::BlockAction};
    PlayerAuthInputPacketBlockActionEntry e;
    e.action = Action::StartBreak;
    e.position = {1, 64, 2};
    e.face = 1;
    in.blockAction = std::vector<PlayerAuthInputPacketBlockActionEntry>{e};
    in.tick = 7;
    PlayerAuthInputPacket out;
    EXPECT_TRUE(Decode(net::Encode(in), out));
    EXPECT_EQ(out.tick, 7);
    EXPECT_EQ(out.inputData.size(), 3);
    ASSERT_TRUE(out.blockAction);
    EXPECT_EQ(out.blockAction->size(), 1);
    EXPECT_EQ((*out.blockAction)[0].position.y, 64);
    net::context::SetProtocol(0);
}

TEST(Packet, HeadRotationsAreTheSameInEveryProtocol) {
    for (const int version : {0, 944, 975, 1001, 2168, 2193}) {

        net::context::SetProtocol(version);
        const std::vector<uint8_t> wire{0x05, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10, 0x40, 0x41};
        MoveEntityPacket move;
        EXPECT_TRUE(Decode(wire, move));
        EXPECT_EQ(move.rotation.pitch, 0x10);
        EXPECT_EQ(move.rotation.yaw, 0x40);
        EXPECT_EQ(move.rotation.headYaw, 0x41);
    }
}

TEST(Packet, MovePlayerInEveryProtocol) {
    for (const int version : {1001, 2168, 2225, 0}) {
        SCOPED_TRACE(version);
        net::context::SetProtocol(version);
        std::vector<uint8_t> wire(25, 0);
        wire[0] = 1;
        wire.insert(wire.end(), {0x00, 0x01, 0x00});
        if (version != 1001) {
            wire.push_back(0x00);
        }
        wire.push_back(0x07);
        MovePlayerPacket move;
        EXPECT_TRUE(Decode(wire, move));
        EXPECT_FALSE(move.teleport);
        EXPECT_TRUE(move.onGround);
        EXPECT_EQ(move.tick, 7);
        EXPECT_EQ(net::Encode(move), wire);

        wire.resize(25);
        wire.insert(wire.end(), {0x02, 0x01, 0x00});
        if (version != 1001) {
            wire.push_back(0x01);
        }
        wire.insert(wire.end(), {0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07});
        EXPECT_TRUE(Decode(wire, move));
        ASSERT_TRUE(move.teleport);
        EXPECT_EQ(move.teleport->cause, MovePlayerPacketTeleportCause::Command);
        EXPECT_EQ(move.tick, 7);
        EXPECT_EQ(net::Encode(move), wire);
    }
}

TEST(Packet, MoveEntityDeltaInEveryProtocol) {
    for (const int version : {944, 975, 1001, 2168, 2193, 2225, 0}) {
        SCOPED_TRACE(version);
        net::context::SetProtocol(version);
        MoveEntityDeltaPacket sent;
        sent.runtimeEntityId = 5;
        sent.y = 70.5f;
        sent.rotY = uint8_t{0x40};
        for (const auto told : {&MoveEntityDeltaPacket::onGround, &MoveEntityDeltaPacket::forceMove,
                                &MoveEntityDeltaPacket::forceMoveLocalEntity}) {
            sent.onGround = sent.forceMove = sent.forceMoveLocalEntity = false;
            sent.*told = true;
            MoveEntityDeltaPacket got;
            ASSERT_TRUE(Decode(net::Encode(sent), got));
            EXPECT_FALSE(got.x || got.z || got.rotX || got.rotZ);
            EXPECT_EQ(got.y, 70.5f);
            EXPECT_EQ(got.rotY, 0x40);
            EXPECT_EQ(got.onGround, sent.onGround);
            EXPECT_EQ(got.forceMove, sent.forceMove);
            EXPECT_EQ(got.forceMoveLocalEntity, sent.forceMoveLocalEntity);
        }
    }

    net::context::SetProtocol(1001);
    MoveEntityDeltaPacket got;
    ASSERT_TRUE(Decode({0x05, 0x42, 0x00, 0x00, 0x00, 0x80, 0x3f}, got));
    EXPECT_FALSE(got.x || got.z || got.rotX || got.rotY || got.rotZ);
    EXPECT_EQ(got.y, 1.0f);
    EXPECT_TRUE(got.onGround);
    EXPECT_FALSE(got.forceMove);
    net::context::SetProtocol(0);
}

TEST(Packet, EveryLegacyPacketRoundTrips) {
    for (const int version : {944, 975, 1001, 2168, 2193}) {
        net::context::SetProtocol(version);
        std::string failed;
        int skipped = 0;
        EXPECT_EQ(RoundTripAll(failed, skipped), 0) << "protocol " << version << "\n" << failed;
    }
    net::context::SetProtocol(0);
}
