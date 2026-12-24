#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "MovementProtocolFixtures.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "network/Stream.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <optional>

namespace {
    using namespace perlin;

    uint32_t Bits(float value) {
        return std::bit_cast<uint32_t>(value);
    }

    bool Has(const proto::PlayerAuthInputPacket& packet, proto::InputData flag) {
        return std::ranges::find(packet.inputData, flag) != packet.inputData.end();
    }

    struct TestWorld final : physics::World {
        bool floor = false;
        physics::BlockShape Query(int, int y, int) const override {
            physics::BlockShape block;
            if (floor && y < 64) {
                block.isAir = false;
                block.boxes.push_back({0, 0, 0, 1, 1, 1});
            }
            return block;
        }
    };

    struct Rig {
        bedrock::GameSession session;
        Input input;
        Options options;
        InputManager controls{input, options};
        LocalPlayer player;
        Camera camera;
        TestWorld world;
        std::vector<proto::PlayerAuthInputPacket> sent;
        bool decoded = true;

        explicit Rig(int protocol) {
            session.BeginReplayMode("movement-effects", 7, protocol);
            MovementProtocolTestAccess::Initialize(session);
            MovementProtocolTestAccess::SettleColumn(session, 0, 0);
            Place(0);
            session.Observers().SetSentTap([this](uint32_t id, const std::vector<uint8_t>& body) {
                if (id != proto::PlayerAuthInputPacket::kId)
                    return;
                proto::PlayerAuthInputPacket packet;
                net::ReadStream stream(body.data(), body.size());
                decoded &= proto::Read(stream, packet) && stream.remaining() == 0;
                sent.push_back(std::move(packet));
            });
        }

        ~Rig() {
            session.Observers().SetSentTap({});
        }

        void Place(float vertical, bool grounded = false) {
            physics::State state;
            state.x = state.z = 0.5;
            state.y = 64;
            state.vy = vertical;
            state.onGround = grounded;
            state.fallDistance = 11.25f;
            MovementProtocolTestAccess::Place(player, state);
            session.Movement().SetPose(0.5f, 64, 0.5f, 0, 0);
        }

        void Effect(int id, int amplifier, int duration,
                    proto::MobEffectPacketEventId event = proto::MobEffectPacketEventId::Add,
                    uint64_t actor = 7, uint64_t stamp = 0) {
            proto::MobEffectPacket packet;
            packet.runtimeEntityId = actor;
            packet.eventId = event;
            packet.effectId = id;
            packet.amplifier = amplifier;
            packet.duration = duration;
            packet.tick = stamp;
            packet.particles = true;
            // Tick zero is the native immediate path. Stamped rewind semantics
            // have separate tests and must not be inferred from this fixture.
            const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
            session.InjectIncoming(packet.kId, net::Encode(packet));
        }

        std::optional<session::EffectState> Effect(int id) const {
            for (const auto& effect : session.Player().EffectsAt(session.Movement().LastAuthTick()))
                if (effect.id == id)
                    return effect;
            return std::nullopt;
        }

        void ServerGlide(uint64_t stamp, bool gliding) {
            proto::SetEntityDataPacket packet;
            packet.runtimeEntityId = 7;
            packet.tick = stamp;
            auto& flags = packet.metadata.emplace_back();
            flags.key = proto::MetadataDictionaryEntryKey::Flags;
            flags.type = proto::MetadataDictionaryEntryType::Long;
            flags.value.emplace<1>(gliding ? static_cast<int64_t>(proto::FlagsMetadataFlags1::Gliding) : 0);
            const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
            session.InjectIncoming(packet.kId, net::Encode(packet));
            MovementProtocolTestAccess::Flags(player, session);
        }

        void ServerFlying(bool flying, bool mayFly = true) {
            proto::UpdateAbilitiesPacket packet;
            auto& layer = packet.abilities.emplace_back();
            layer.type = static_cast<proto::AbilityLayersType>(1);
            constexpr uint32_t flyingBit = 1u << 9, mayFlyBit = 1u << 10;
            layer.allowed = flyingBit | mayFlyBit;
            layer.enabled = (mayFly ? mayFlyBit : 0) | (flying ? flyingBit : 0);
            const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
            session.InjectIncoming(packet.kId, net::Encode(packet));
        }

        const proto::PlayerAuthInputPacket& Step() {
            const size_t count = sent.size();
            MovementProtocolTestAccess::Effects(player, session);
            MovementProtocolTestAccess::Tick(player, session, controls, camera, world);
            EXPECT_EQ(sent.size(), count + 1)
                << "a real local-player tick emits one fully decoded movement packet";
            EXPECT_TRUE(decoded);
            static const proto::PlayerAuthInputPacket empty;
            if (sent.size() == count)
                return empty;
            const auto& packet = sent.back();
            const auto& state = player.State();
            EXPECT_EQ(packet.tick, session.Movement().LastAuthTick())
                << "wire tick, vertical velocity and eye position reflect the completed simulation";
            EXPECT_EQ(Bits(packet.delta.y), Bits(static_cast<float>(state.vy)));
            EXPECT_EQ(Bits(packet.position.y), Bits(static_cast<float>(state.y) + kPlayerEyeHeight));
            return packet;
        }
    };
}

namespace perlin::test {
    class MovementEffects : public testing::TestWithParam<int> {};
    INSTANTIATE_TEST_SUITE_P(Protocols, MovementEffects, testing::Values(944, 2193, kBedrockProtocol),
                             testing::PrintToStringParamName());

    TEST_P(MovementEffects, SlowFallingChangesTheDescent) {
        const int protocol = GetParam();
        // The bits come from the gravity and drag of the game, not from the helpers of Perlin.
        for (const auto& [vertical, expected] : std::array<std::pair<float, uint32_t>, 3>{
                 {{-0.25f, 0xbe827525u}, {0.0f, 0xbda0902eu}, {0.25f, 0x3e2a9931u}}}) {
            Rig rig(protocol);
            rig.Effect(27, 0, 100);
            rig.Place(vertical);
            const auto& packet = rig.Step();
            EXPECT_EQ(Bits(packet.delta.y), expected)
                << "slow falling changes descent gravity only for strictly negative velocity";
            if (vertical < 0)
                EXPECT_EQ(rig.player.State().fallDistance, 0)
                    << "slow falling resets simulated fall distance during descent";
        }
    }

    TEST_P(MovementEffects, InfiniteSlowFalling) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Effect(27, 0, -1);
        rig.Place(-0.25f);
        constexpr std::array<uint32_t, 6> descent{0xbe827525u, 0xbe84ddb5u, 0xbe8739f0u,
                                                  0xbe898a15u, 0xbe8bce63u, 0xbe8e0716u};
        for (uint32_t expected : descent)
            EXPECT_EQ(Bits(rig.Step().delta.y), expected)
                << "an infinite slow-falling packet remains active over successive movement frames";
        rig.Effect(27, 0, 0, proto::MobEffectPacketEventId::Remove);
        EXPECT_FALSE(rig.Effect(27)) << "a removal packet clears the local effect";
        rig.Place(0);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0xbda0902eu)
            << "the first frame after removal restores normal gravity";
    }

    TEST_P(MovementEffects, OtherActorsAreIgnored) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Effect(27, 0, 100, proto::MobEffectPacketEventId::Add, 8);
        EXPECT_FALSE(rig.Effect(27)) << "another actor's effect cannot alter local physics";
        for (uint8_t event : {uint8_t{0}, uint8_t{4}, uint8_t{255}})
            rig.Effect(27, 0, 100, static_cast<proto::MobEffectPacketEventId>(event));
        EXPECT_FALSE(rig.Effect(27)) << "unknown effect events cannot install slow falling";
    }

    TEST_P(MovementEffects, LevitationBeatsSlowFalling) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Effect(27, 0, -1);
        rig.Effect(24, 0, 40);
        rig.Place(-0.25f);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0xbe3eab37u)
            << "levitation takes precedence over slow-falling ground gravity";
        rig.Effect(24, 0, 0, proto::MobEffectPacketEventId::Remove);
        rig.Place(-0.25f);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0xbe827525u)
            << "removing levitation reveals the still-active slow-falling effect";
    }

    TEST_P(MovementEffects, GlidingUnderLevitation) {
        const int protocol = GetParam();
        Rig rig(protocol);
        MovementProtocolTestAccess::Wear(rig.session, 1, "minecraft:elytra");
        rig.input.OnKeyDown(rig.options.GetKey(Action::Jump).code);
        rig.Effect(24, 0, 100);
        rig.Place(0);
        const auto& start = rig.Step();
        EXPECT_TRUE(rig.player.Gliding())
            << "an airborne elytra input begins gliding with levitation still active";
        EXPECT_TRUE(Has(start, proto::InputData::StartGliding));
        EXPECT_EQ(Bits(start.delta.y), 0xbb86bdf6u)
            << "a live levitation packet modifies the resolved glide velocity after glide drag";
        rig.Effect(27, 0, -1);
        rig.Place(0);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0x3c06f049u)
            << "slow-falling glide acceleration and post-move levitation both affect the wire velocity";
        rig.Effect(24, 0, 0, proto::MobEffectPacketEventId::Remove);
        rig.Place(0);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0xbb1081c3u)
            << "removing levitation preserves gliding and its remaining slow-falling acceleration";
    }

    TEST_P(MovementEffects, ServerFlagsAroundTheGlide) {
        const int protocol = GetParam();
        // The server's gliding flag counts from the tick it is stamped with.
        Rig rig(protocol);
        MovementProtocolTestAccess::SetRewindWindow(rig.session, 20);
        MovementProtocolTestAccess::Wear(rig.session, 1, "minecraft:elytra");
        rig.Place(-0.1f);
        const auto before = rig.Step().tick;
        const auto jump = rig.options.GetKey(Action::Jump).code;
        rig.input.OnKeyDown(jump);
        const auto start = rig.Step().tick;
        for (int tick = 0; tick < 3; ++tick)
            rig.Step();
        const auto gliding = rig.player.State();
        rig.ServerGlide(before, false);
        rig.ServerGlide(start, true);
        EXPECT_TRUE(rig.player.Gliding())
            << "flags from before the glide, or agreeing with it, change nothing";
        EXPECT_EQ(rig.player.State().y, gliding.y);
        rig.ServerGlide(start, false);
        EXPECT_FALSE(rig.player.Gliding())
            << "a refused glide ends at once and the ticks since are simulated without it";
        EXPECT_NE(rig.player.State().y, gliding.y);
        const auto& refused = rig.Step();
        EXPECT_FALSE(Has(refused, proto::InputData::StopGliding))
            << "a glide that the server ended is not reported as the player's own stop";
        rig.ServerGlide(refused.tick, true);
        EXPECT_TRUE(rig.player.Gliding()) << "the server can resume the glide";
        MovementProtocolTestAccess::SetRewindWindow(rig.session, 0);
        rig.ServerGlide(0, false);
        EXPECT_FALSE(rig.player.Gliding()) << "without a rewind window the flag applies immediately";
    }

    TEST_P(MovementEffects, FlightStartsBeforeTheServerAnswers) {
        const int protocol = GetParam();
        // Flight toggles on the second jump and then follows the server's answer.
        Rig rig(protocol);
        BlockLibrary blocks;
        const auto jump = rig.options.GetKey(Action::Jump).code;
        const auto frame = [&](bool down) {
            down ? rig.input.OnKeyDown(jump) : rig.input.OnKeyUp(jump);
            rig.player.Update(rig.session, rig.controls, rig.camera, blocks, 0.051f);
        };
        rig.ServerFlying(false);
        frame(false);
        const auto toggle = [&] {
            for (bool down : {true, false, true, false})
                frame(down);
        };
        toggle();
        EXPECT_TRUE(rig.player.Flying()) << "a double jump starts flying before the server answers";
        const auto reports = [&](proto::InputData flag) {
            return std::ranges::count_if(rig.sent, [&](const auto& packet) {
                return Has(packet, flag);
            });
        };
        EXPECT_EQ(reports(proto::InputData::StartFlying), std::ptrdiff_t{1}) << "the start is reported once";
        rig.ServerFlying(true);
        frame(false);
        EXPECT_TRUE(rig.player.Flying()) << "a confirmation keeps the flight";
        toggle();
        EXPECT_FALSE(rig.player.Flying()) << "a second double jump stops flying";
        rig.ServerFlying(false);
        frame(false);
        toggle();
        rig.ServerFlying(false);
        frame(false);
        EXPECT_FALSE(rig.player.Flying()) << "a refusal ends the flight without waiting";
        toggle();
        const auto stops = reports(proto::InputData::StopFlying);
        rig.ServerFlying(false, false);
        frame(false);
        EXPECT_FALSE(rig.player.Flying()) << "losing the permission ends the flight";
        EXPECT_EQ(reports(proto::InputData::StopFlying), stops)
            << "a flight that the server ended is not reported as the player's own stop";
    }

    TEST_P(MovementEffects, WeakerUpdatesAreIgnored) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Effect(24, 2, 40);
        rig.Effect(24, 1, 200, proto::MobEffectPacketEventId::Update);
        const auto strong = rig.Effect(24);
        ASSERT_TRUE(strong) << "a weaker update cannot replace the stronger active magnitude or duration";
        EXPECT_EQ(strong->amplifier, 2);
        EXPECT_EQ(strong->ticks, 40);
        rig.Place(-0.25f);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0xbe2a9931u)
            << "the retained stronger effect controls the next outgoing velocity";
        rig.Effect(24, 2, 5, proto::MobEffectPacketEventId::Update);
        const auto shorter = rig.Effect(24);
        ASSERT_TRUE(shorter) << "an equal amplifier with shorter duration preserves elapsed remaining time";
        EXPECT_EQ(shorter->ticks, 39);
        rig.Effect(24, 2, 60, proto::MobEffectPacketEventId::Update);
        const auto longer = rig.Effect(24);
        ASSERT_TRUE(longer) << "an equal amplifier may extend the active duration";
        EXPECT_EQ(longer->ticks, 60);
        rig.Effect(24, 3, 2, proto::MobEffectPacketEventId::Update);
        const auto stronger = rig.Effect(24);
        ASSERT_TRUE(stronger) << "a stronger update replaces duration even when the new duration is shorter";
        EXPECT_EQ(stronger->amplifier, 3);
        EXPECT_EQ(stronger->ticks, 2);
        rig.Place(-0.25f);
        EXPECT_EQ(Bits(rig.Step().delta.y), 0xbe20902eu)
            << "a stronger effect changes the actual packet velocity";
    }

    TEST_P(MovementEffects, FiniteUpdateKeepsTheInfiniteEffect) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Effect(27, 0, -1);
        rig.Effect(27, 0, 1, proto::MobEffectPacketEventId::Update);
        EXPECT_TRUE(rig.Effect(27)) << "an equal-amplifier finite update cannot shorten an infinite effect";
        EXPECT_EQ(rig.Effect(27)->ticks, -1);
        rig.Effect(27, 0, 0, static_cast<proto::MobEffectPacketEventId>(0));
        EXPECT_TRUE(rig.Effect(27)) << "an unknown event cannot remove or replace an existing effect";
        EXPECT_EQ(rig.Effect(27)->ticks, -1);
    }

    TEST_P(MovementEffects, FutureStampKeepsTheFullDuration) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Effect(27, 0, 3, proto::MobEffectPacketEventId::Add, 7, 1000);
        EXPECT_TRUE(rig.Effect(27)) << "a future packet timestamp applies the full live duration on receipt";
        EXPECT_EQ(rig.Effect(27)->ticks, 3);
        rig.Place(-0.25f);
        rig.Step();
        EXPECT_TRUE(rig.Effect(27)) << "a future timestamp cannot postpone the live effect countdown";
        EXPECT_EQ(rig.Effect(27)->ticks, 2);
        rig.Step();
        rig.Step();
        EXPECT_FALSE(rig.Effect(27)) << "finite future-stamped effects expire after their actual duration";
    }

    TEST_P(MovementEffects, SprintJumpGait) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.world.floor = true;
        rig.Place(0, true);
        // The sprint crosses the north edge of the spawn column on tick two.
        MovementProtocolTestAccess::SettleColumn(rig.session, 0, -1);
        MovementProtocolTestAccess::SettleColumn(rig.session, 0, -2);
        const auto key = rig.options.GetKey(Action::Jump).code;
        rig.input.OnKeyDown(rig.options.GetKey(Action::Forward).code);
        rig.input.OnKeyDown(rig.options.GetKey(Action::Sprint).code);
        unsigned takeoffs = 0;
        for (int tick = 0; tick < 40; ++tick) {
            if (tick % 2 == 0)
                rig.input.OnKeyDown(key);
            else
                rig.input.OnKeyUp(key);
            const auto& packet = rig.Step();
            takeoffs += Has(packet, proto::InputData::StartJumping);
            EXPECT_EQ(rig.player.JumpGait(), !rig.player.State().onGround)
                << "sprint jump gait follows flight through repeated jump presses";
        }
        EXPECT_GE(takeoffs, 2) << "only real takeoffs advance the jump animation serial";
        EXPECT_EQ(takeoffs, rig.player.JumpSerial());
    }

    TEST_P(MovementEffects, JumpBoostWithSlowFalling) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.world.floor = true;
        rig.Place(0, true);
        rig.Effect(27, 0, -1);
        rig.Effect(8, 1, 100);
        rig.input.OnKeyDown(rig.options.GetKey(Action::Jump).code);
        const auto& packet = rig.Step();
        EXPECT_EQ(Bits(packet.delta.y), 0x3f0779a7u)
            << "jump boost and slow falling preserve the native ascending jump impulse and drag";
        EXPECT_TRUE(Has(packet, proto::InputData::StartJumping))
            << "the boosted ground jump reports both the start action and held raw input";
        EXPECT_TRUE(Has(packet, proto::InputData::JumpCurrentRaw));
        const auto& airborne = rig.Step();
        EXPECT_FALSE(Has(airborne, proto::InputData::StartJumping))
            << "holding jump in the air cannot repeat the ground-jump action";
        EXPECT_TRUE(Has(airborne, proto::InputData::JumpCurrentRaw));
    }
}
