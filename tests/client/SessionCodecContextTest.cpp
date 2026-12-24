#include "client/systems/multiplayer/bedrock/GameSession.hpp"

#include <gtest/gtest.h>
#include <atomic>
#include <barrier>
#include <chrono>
#include <functional>
#include <future>
#include <thread>

namespace {
    using namespace perlin;

    template <class Packet> std::vector<uint8_t> Wire(const Packet& packet, int protocol, int shield = -1) {
        const net::context::ScopedSettings context({protocol, shield});
        return net::Encode(packet);
    }

    void Registry(GameSession& session, int shield) {
        proto::ItemRegistryPacket packet;
        proto::ItemstatesEntry item;
        item.name = shield >= 0 ? "minecraft:shield" : "minecraft:stone";
        item.runtimeId = static_cast<int16_t>(shield >= 0 ? shield : 1);
        packet.itemstates.push_back(item);
        session.InjectIncoming(packet.kId, Wire(packet, session.Connection().Protocol()));
    }

    proto::InventorySlotPacket Shield(int runtimeId) {
        proto::InventorySlotPacket packet;
        packet.windowId = proto::WindowIDVarint::Inventory;
        packet.item.networkId = runtimeId;
        packet.item.count = 1;
        packet.item.hasStackId = true;
        packet.item.stackId = 42;
        proto::ItemExtraDataWithBlockingTick extra;
        extra.blockingTick = 123456789;
        packet.item.extra = extra;
        return packet;
    }

    struct ResetWhileWriting {
        proto::PlaySoundPacket packet;
        std::function<void()> reset;
        static constexpr uint32_t kId = proto::PlaySoundPacket::kId;
        static constexpr const char* kName = "codec_profile_reset_test";
    };

    void Write(net::WriteStream& stream, const ResetWhileWriting& value) {
        Write(stream, value.packet);
        value.reset();
    }
}

namespace perlin::test {
    class SessionCodecContext : public testing::Test {
    protected:
        void SetUp() override {
            older.BeginReplayMode("older", 7, oldProtocol);
            current.BeginReplayMode("current", 8, kBedrockProtocol);
        }
        void TearDown() override {
            net::context::SetProtocol(defaultProtocol);
            net::context::SetShieldItemID(defaultShield);
        }

        static proto::PlaySoundPacket Tone() {
            proto::PlaySoundPacket play;
            play.name = "context.tone";
            play.coordinates = {8, 16, 24};
            play.volume = 1;
            play.pitch = 0.75f;
            play.loopCount = 3;
            play.bypassListenerRangeCheck = true;
            play.handle = 42;
            play.playbackPositionSeconds = 0.5f;
            return play;
        }

        static constexpr int oldProtocol = 944;
        const int32_t defaultProtocol = net::context::ProtocolSlot().load();
        const int32_t defaultShield = net::context::ShieldItemIdSlot().load();
        bedrock::GameSession older, current;
        const proto::PlaySoundPacket play = Tone();
        const std::vector<uint8_t> oldWire = Wire(play, oldProtocol);
        const std::vector<uint8_t> currentWire = Wire(play, kBedrockProtocol);
        std::vector<uint8_t> sent;
        int tapProtocol = 0, tapShield = 0;
    };

    TEST_F(SessionCodecContext, DecodingUsesTheSessionProfile) {
        EXPECT_FALSE(oldWire.empty()) << "the two session fixtures use structurally different wire profiles";
        EXPECT_LT(oldWire.size(), currentWire.size());

        net::context::SetProtocol(kBedrockProtocol);
        older.InjectIncoming(play.kId, oldWire);
        auto oldSounds = older.Events().TakeSounds();
        ASSERT_EQ(oldSounds.size(), 1)
            << "older session decoding ignores another session's current global profile";
        EXPECT_EQ(oldSounds[0].name, play.name);
        EXPECT_EQ(oldSounds[0].loopCount, 0);
        EXPECT_FALSE(oldSounds[0].handle);
        net::context::SetProtocol(oldProtocol);
        current.InjectIncoming(play.kId, currentWire);
        auto currentSounds = current.Events().TakeSounds();
        ASSERT_EQ(currentSounds.size(), 1)
            << "current session retains fields absent from the old global profile";
        EXPECT_EQ(currentSounds[0].loopCount, 3);
        EXPECT_EQ(currentSounds[0].handle, play.handle);
        EXPECT_EQ(currentSounds[0].playbackPositionSeconds, play.playbackPositionSeconds);
    }

    TEST_F(SessionCodecContext, SendingUsesTheSessionProfile) {
        older.Observers().SetSentTap([&](uint32_t, const auto& body) {
            sent = body;
            tapProtocol = net::context::Protocol();
            tapShield = net::context::ShieldItemID();
        });
        net::context::SetProtocol(kBedrockProtocol);
        EXPECT_TRUE(older.Send(play))
            << "reliable send binds its owning session through encoding and transport callbacks";
        EXPECT_EQ(sent, oldWire);
        EXPECT_EQ(tapProtocol, oldProtocol);
        EXPECT_TRUE(older.SendUnreliable(play)) << "unreliable send uses the same owning profile";
        EXPECT_EQ(sent, oldWire);
        EXPECT_EQ(tapProtocol, oldProtocol);
        EXPECT_TRUE(older.SendRaw(play.kId, oldWire))
            << "raw-send transport logging and callbacks bind their owning session";
        EXPECT_EQ(tapProtocol, oldProtocol);
    }

    TEST_F(SessionCodecContext, NestedDispatch) {
        bool nestedRan = false;
        current.Observers().SetSentTap([&](uint32_t, const auto& body) {
            EXPECT_EQ(net::context::Protocol(), kBedrockProtocol)
                << "a nested send temporarily binds the other session";
            EXPECT_EQ(body, currentWire);
        });
        older.On<proto::PlaySoundPacket>([&](const auto&) {
            EXPECT_EQ(net::context::Protocol(), oldProtocol)
                << "incoming callback runs in its packet profile";
            EXPECT_TRUE(current.Send(play)) << "nested send succeeds";
            EXPECT_EQ(net::context::Protocol(), oldProtocol)
                << "return from the nested session restores the outer callback's codec";
            EXPECT_EQ(net::Encode(play), oldWire);
            nestedRan = true;
        });
        net::context::SetProtocol(1001);
        older.InjectIncoming(play.kId, oldWire);
        EXPECT_TRUE(nestedRan) << "return from dispatch restores the standalone caller's default";
        EXPECT_EQ(net::context::Protocol(), 1001);
    }

    TEST_F(SessionCodecContext, SimultaneousSends) {
        net::context::SetProtocol(1001);
        // Both callbacks wait inside their send, so a binding shared by the process fails.
        std::barrier simultaneous(2);
        std::atomic<bool> oldConcurrent{false}, currentConcurrent{false};
        older.Observers().SetSentTap([&](uint32_t, const auto& body) {
            simultaneous.arrive_and_wait();
            oldConcurrent = net::context::Protocol() == oldProtocol && body == oldWire;
            simultaneous.arrive_and_wait();
        });
        current.Observers().SetSentTap([&](uint32_t, const auto& body) {
            simultaneous.arrive_and_wait();
            currentConcurrent = net::context::Protocol() == kBedrockProtocol && body == currentWire;
            simultaneous.arrive_and_wait();
        });
        std::thread oldSender([&] {
            if (!older.Send(play))
                simultaneous.arrive_and_drop();
        });
        std::thread currentSender([&] {
            if (!current.Send(play))
                simultaneous.arrive_and_drop();
        });
        oldSender.join();
        currentSender.join();
        EXPECT_TRUE(oldConcurrent) << "simultaneous sessions keep independent thread bindings";
        EXPECT_TRUE(currentConcurrent);
        EXPECT_EQ(net::context::Protocol(), 1001) << "worker scopes do not change the main thread's default";
        older.Observers().SetSentTap({});
    }

    TEST_F(SessionCodecContext, ProfileChangeDuringASend) {
        older.Observers().SetSentTap([&](uint32_t, const auto& body) {
            sent = body;
            tapProtocol = net::context::Protocol();
        });
        EXPECT_TRUE(older.Send(ResetWhileWriting{play,
                                                 [&] {
                                                     older.BeginReplayMode("replacement", 7,
                                                                           kBedrockProtocol);
                                                 }}))
            << "transport callbacks retain the encoding snapshot if the session profile changes";
        EXPECT_EQ(sent, oldWire);
        EXPECT_EQ(tapProtocol, oldProtocol);
        older.BeginReplayMode("older", 7, oldProtocol);
        older.Observers().SetSentTap({});
    }

    TEST_F(SessionCodecContext, ShieldIds) {
        Registry(older, 17);
        Registry(current, 99);
        auto oldShield = Shield(17);
        auto currentShield = Shield(99);
        const auto oldShieldWire = Wire(oldShield, oldProtocol, 17);
        const auto currentShieldWire = Wire(currentShield, kBedrockProtocol, 99);
        bool oldShieldRead = false, currentShieldRead = false;
        older.On<proto::InventorySlotPacket>([&](const auto& packet) {
            if (const auto* extra = std::get_if<proto::ItemExtraDataWithBlockingTick>(&packet.item.extra))
                oldShieldRead = packet.item.networkId == 17 && extra->blockingTick == 123456789;
        });
        current.On<proto::InventorySlotPacket>([&](const auto& packet) {
            if (const auto* extra = std::get_if<proto::ItemExtraDataWithBlockingTick>(&packet.item.extra))
                currentShieldRead = packet.item.networkId == 99 && extra->blockingTick == 123456789;
        });
        older.InjectIncoming(oldShield.kId, oldShieldWire);
        net::context::SetShieldItemID(17);
        current.InjectIncoming(currentShield.kId, currentShieldWire);
        EXPECT_TRUE(oldShieldRead) << "item decoding uses each session's shield registry ID";
        EXPECT_TRUE(currentShieldRead);
        older.Observers().SetSentTap([&](uint32_t, const auto& body) {
            sent = body;
            tapShield = net::context::ShieldItemID();
        });
        net::context::SetShieldItemID(99);
        EXPECT_TRUE(older.Send(oldShield))
            << "shield encoding is isolated from another registry's process default";
        EXPECT_EQ(sent, oldShieldWire);
        EXPECT_EQ(tapShield, 17);
        proto::ItemRegistryPacket extension;
        proto::ItemstatesEntry custom;
        custom.name = "test:custom_item";
        custom.runtimeId = 500;
        extension.itemstates.push_back(custom);
        older.InjectIncoming(extension.kId, Wire(extension, oldProtocol));
        EXPECT_TRUE(older.Send(oldShield)) << "a custom-only registry preserves the existing shield codec ID";
        EXPECT_EQ(sent, oldShieldWire);
        EXPECT_EQ(tapShield, 17);
        Registry(older, -1);
        EXPECT_TRUE(older.SendRaw(play.kId, oldWire))
            << "a replacement registry without a shield removes the previous session ID";
        EXPECT_EQ(tapShield, -1);
        older.Observers().SetSentTap({});
    }

    TEST_F(SessionCodecContext, ReplayClientPackets) {
        proto::AnimatePacket swing;
        swing.actionId = proto::AnimatePacketActionId::SwingArm;
        swing.runtimeEntityId = 7;
        swing.hasSwingSource = true;
        swing.swingSource = "context";
        net::context::SetProtocol(kBedrockProtocol);
        older.InjectClientPacket(swing.kId, Wire(swing, oldProtocol));
        std::vector<session::ReplayClientEvent> clientEvents;
        older.Observers().TakeReplayClientEvents(clientEvents);
        ASSERT_EQ(clientEvents.size(), 1) << "outgoing replay packet decoding binds its recording's profile";
        EXPECT_EQ(clientEvents[0].kind, session::ReplayClientEvent::Kind::Swing);

        proto::PlayerActionPacket direct;
        direct.action = proto::Action::StartBreak;
        direct.position = {1, 64, 2};
        direct.face = 1;
        current.InjectClientPacket(direct.kId, Wire(direct, kBedrockProtocol));

        proto::PlayerAuthInputPacket input;
        input.inputData = {proto::InputData::BlockAction};
        input.blockAction = std::vector<proto::PlayerAuthInputPacketBlockActionEntry>{
            {proto::Action::StartBreak, {3, 65, 4}, 2}, {proto::Action::StartBreak, {5, 66, 6}, 3}};
        current.InjectClientPacket(input.kId, Wire(input, kBedrockProtocol));
        clientEvents.clear();
        current.Observers().TakeReplayClientEvents(clientEvents);
        EXPECT_EQ(clientEvents.size(), 3) << "direct and embedded replay actions are each dispatched once";
        if (clientEvents.size() == 3) {
            for (int i = 0; i < 3; ++i) {
                const auto& event = clientEvents[static_cast<size_t>(i)];
                EXPECT_EQ(event.kind, session::ReplayClientEvent::Kind::BlockAction)
                    << "block actions preserve wire order, position and face";
                EXPECT_EQ(event.action, static_cast<uint32_t>(proto::Action::StartBreak));
                EXPECT_EQ(event.x, 1 + 2 * i);
                EXPECT_EQ(event.y, 64 + i);
                EXPECT_EQ(event.z, 2 + 2 * i);
                EXPECT_EQ(event.face, i + 1);
            }
        }
    }

    TEST_F(SessionCodecContext, DeferredPackets) {
        Registry(older, 17);
        struct Deferred {
            std::promise<void> entered, release;
            std::shared_future<void> released = release.get_future().share();
            std::promise<net::context::Settings> observed;
            std::atomic<int> calls{0};
        };
        const auto deferred = std::make_shared<Deferred>();
        auto enteredFuture = deferred->entered.get_future();
        auto observedFuture = deferred->observed.get_future();
        older.On<proto::ClientCacheMissResponsePacket>([deferred](const auto&) {
            if (deferred->calls.fetch_add(1) == 0) {
                deferred->entered.set_value();
                deferred->released.wait();
            } else {
                deferred->observed.set_value({net::context::Protocol(), net::context::ShieldItemID()});
            }
        });
        proto::ClientCacheMissResponsePacket emptyCache;
        const auto cacheWire = Wire(emptyCache, oldProtocol, 17);
        older.InjectIncoming(emptyCache.kId, cacheWire);
        const bool enteredWorker =
            enteredFuture.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
        EXPECT_TRUE(enteredWorker) << "deferred packet reaches its worker";
        if (enteredWorker) {
            older.InjectIncoming(emptyCache.kId, cacheWire);
            older.BeginReplayMode("replacement", 9, kBedrockProtocol);
        }
        deferred->release.set_value();
        if (enteredWorker) {
            const bool completed =
                observedFuture.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
            ASSERT_TRUE(completed) << "queued packet completes after the profile changes";
            const auto settings = observedFuture.get();
            EXPECT_EQ(settings.protocol, oldProtocol)
                << "deferred packets retain their enqueue-time protocol and registry snapshot";
            EXPECT_EQ(settings.shieldItemId, 17);
        }
        older.WaitChunkWorkIdle();
    }
}
