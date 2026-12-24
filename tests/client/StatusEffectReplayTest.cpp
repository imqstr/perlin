#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "MovementProtocolFixtures.hpp"
#include "network/Stream.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <optional>

namespace {
    using namespace perlin;

    struct Rig {
        bedrock::GameSession session;
        LocalPlayer player;

        explicit Rig(int protocol) {
            session.BeginReplayMode("effect-replay", 7, protocol);
            MovementProtocolTestAccess::Initialize(session);
            MovementProtocolTestAccess::SetAuthTick(session, 108);
            physics::State state;
            state.y = 64;
            MovementProtocolTestAccess::Place(player, state);
            session.Movement().SetPose(0, 64, 0, 0, 0);
        }

        void Frames(int id, int amplifier, int duration) {
            for (int frame = 0; frame < 8; ++frame) {
                const int remaining = duration == -1 ? -1 : std::max(0, duration - frame);
                std::vector<session::EffectState> effects;
                movement::StatusEffects status;
                if (remaining) {
                    effects.push_back({id, amplifier, remaining, false, true});
                    if (id == 24)
                        status.levitation = amplifier + 1;
                    else if (id == 8)
                        status.jumpBoost = amplifier + 1;
                    else if (id == 27)
                        status.slowFalling = true;
                }
                // These frames isolate effect-history propagation from collision-world replay.
                // Live physics and outgoing packets are exercised by MovementEffects.
                MovementProtocolTestAccess::EffectFrame(player, 101 + frame, effects, status);
            }
        }

        void Update(int id, int amplifier, int duration, uint64_t tick,
                    proto::MobEffectPacketEventId event = proto::MobEffectPacketEventId::Update) {
            proto::MobEffectPacket packet;
            packet.runtimeEntityId = 7;
            packet.eventId = event;
            packet.effectId = id;
            packet.amplifier = amplifier;
            packet.duration = duration;
            packet.tick = tick;
            session.InjectIncoming(packet.kId, net::Encode(packet));
            MovementProtocolTestAccess::Effects(player, session);
        }

        std::optional<session::EffectState> Effect(size_t index, int id) const {
            const auto& effects = MovementProtocolTestAccess::FrameEffects(player, index);
            const auto found = std::find_if(effects.begin(), effects.end(), [id](const auto& effect) {
                return effect.id == id;
            });
            return found == effects.end() ? std::nullopt : std::optional{*found};
        }
    };
}

namespace perlin::test {
    class StatusEffectReplay : public testing::TestWithParam<int> {};
    INSTANTIATE_TEST_SUITE_P(Protocols, StatusEffectReplay, testing::Values(2193, 2225),
                             testing::PrintToStringParamName());

    TEST_P(StatusEffectReplay, IgnoredWeakerEffectStaysAbsent) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(24, 3, 3);
        rig.Update(24, 1, 40, 100);
        for (size_t frame = 0; frame < 8; ++frame) {
            const auto effect = rig.Effect(frame, 24);
            EXPECT_TRUE(frame < 3
                            ? effect && effect->amplifier == 3 && effect->ticks == 3 - static_cast<int>(frame)
                            : !effect)
                << "an ignored weaker effect stays absent after the stronger effect expires";
            EXPECT_EQ(MovementProtocolTestAccess::FrameOrders(rig.player, frame)
                          .get<movement::StatusEffects>()
                          .levitation,
                      frame < 3 ? 4 : 0)
                << "replay physics uses the effective merged levitation level";
        }
    }

    TEST_P(StatusEffectReplay, ShorterUpdatesKeepTheHistory) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(8, 1, 6);
        rig.Update(8, 1, 2, 100);
        EXPECT_TRUE(rig.Effect(4, 8)) << "same-amplifier shortening cannot truncate a historical effect";
        EXPECT_EQ(rig.Effect(4, 8)->ticks, 2);
        EXPECT_FALSE(rig.Effect(6, 8));
        rig.Update(8, 4, 2, 100);
        for (size_t frame = 0; frame < 8; ++frame) {
            EXPECT_EQ(MovementProtocolTestAccess::FrameOrders(rig.player, frame)
                          .get<movement::StatusEffects>()
                          .jumpBoost,
                      frame < 2 ? 5 : 0)
                << "a stronger short effect replaces the old effect without restoring it later";
        }
    }

    TEST_P(StatusEffectReplay, InfiniteDurationSurvivesFiniteUpdates) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(27, 0, -1);
        rig.Update(27, 0, 1, 100);
        EXPECT_TRUE(rig.Effect(7, 27))
            << "finite same-amplifier updates preserve historical infinite duration";
        EXPECT_EQ(rig.Effect(7, 27)->ticks, -1);
        rig.Update(27, 0, 0, 104, proto::MobEffectPacketEventId::Remove);
        EXPECT_TRUE(
            MovementProtocolTestAccess::FrameOrders(rig.player, 3).get<movement::StatusEffects>().slowFalling)
            << "a stamped removal first affects the frame after its stamp";
        EXPECT_FALSE(MovementProtocolTestAccess::FrameOrders(rig.player, 4)
                         .get<movement::StatusEffects>()
                         .slowFalling);
        rig.Update(27, 1, 20, 100);
        EXPECT_TRUE(rig.Effect(3, 27)) << "replaying an earlier update preserves a later recorded removal";
        EXPECT_EQ(rig.Effect(3, 27)->amplifier, 1);
        EXPECT_FALSE(rig.Effect(4, 27));
        EXPECT_FALSE(rig.Effect(7, 27));
    }

    TEST_P(StatusEffectReplay, EarlierCorrectionReappliesLaterUpdates) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(24, 0, 0);
        rig.Update(24, 2, 2, 106, proto::MobEffectPacketEventId::Add);
        rig.Update(24, 1, 20, 100);
        for (size_t frame = 0; frame < 8; ++frame) {
            EXPECT_EQ(MovementProtocolTestAccess::FrameOrders(rig.player, frame)
                          .get<movement::StatusEffects>()
                          .levitation,
                      frame < 6 ? 2 : 3)
                << "an earlier stamped correction reapplies later recorded stronger updates";
        }
        EXPECT_EQ(MovementProtocolTestAccess::EffectEvents(rig.player, 0), size_t{1})
            << "the earlier update is recorded at its first affected frame";
        EXPECT_EQ(MovementProtocolTestAccess::EffectEvents(rig.player, 6), size_t{1})
            << "the later update retains its separate frame boundary";
    }

    TEST_P(StatusEffectReplay, UpdateOlderThanTheHistory) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(24, 0, 0);
        rig.Update(24, 2, 4, 98);
        EXPECT_TRUE(rig.Effect(0, 24))
            << "an update older than retained history is aged to its first replayed frame";
        EXPECT_EQ(rig.Effect(0, 24)->ticks, 2);
        EXPECT_TRUE(rig.Effect(1, 24));
        EXPECT_EQ(rig.Effect(1, 24)->ticks, 1);
        EXPECT_FALSE(rig.Effect(2, 24));
    }

    TEST_P(StatusEffectReplay, FutureStampKeepsTheHistory) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(27, 0, 0);
        rig.Update(27, 0, 2, 200);
        EXPECT_FALSE(rig.Effect(0, 27))
            << "a future stamp preserves the historical frames and records the live boundary";
        EXPECT_FALSE(rig.Effect(7, 27));
        EXPECT_EQ(MovementProtocolTestAccess::PendingEffects(rig.player), 1);
        rig.Update(27, 0, 2, 0);
        EXPECT_FALSE(rig.Effect(0, 27)) << "an unstamped event applies live without rewriting older history";
        EXPECT_FALSE(rig.Effect(7, 27));
        EXPECT_EQ(MovementProtocolTestAccess::PendingEffects(rig.player), 2);
    }

    TEST_P(StatusEffectReplay, FailedSendKeepsTheEvent) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Frames(27, 0, 0);
        rig.Update(27, 0, 4, 0);
        MovementProtocolTestAccess::SettleColumn(rig.session, 0, 0);
        struct Air final : physics::World {
            physics::BlockShape Query(int, int, int) const override {
                return {};
            }
        } world;
        Input input;
        Options options;
        InputManager controls(input, options);
        Camera camera;
        MovementProtocolTestAccess::ReplayTransport(rig.session, false);
        MovementProtocolTestAccess::Tick(rig.player, rig.session, controls, camera, world);
        EXPECT_EQ(rig.session.Movement().LastAuthTick(), 109)
            << "a failed send retains an unrecorded effect event while simulation time advances";
        EXPECT_EQ(MovementProtocolTestAccess::PendingEffects(rig.player), 1);
        MovementProtocolTestAccess::ReplayTransport(rig.session, true);
        MovementProtocolTestAccess::Tick(rig.player, rig.session, controls, camera, world);
        EXPECT_EQ(MovementProtocolTestAccess::PendingEffects(rig.player), 0)
            << "the next accepted frame records the retained effect event once";
        EXPECT_EQ(MovementProtocolTestAccess::EffectEvents(rig.player, 8), 1);
        const auto& event = MovementProtocolTestAccess::EffectEvent(rig.player, 8, 0);
        EXPECT_EQ(event.tick, 109) << "an unstamped event ages from reception through a failed-send gap";
        EXPECT_EQ(event.duration, 3);
    }
}
