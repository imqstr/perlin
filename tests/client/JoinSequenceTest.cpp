#include "MovementProtocolFixtures.hpp"
#include "client/systems/multiplayer/BlobCache.hpp"
#include "network/Stream.hpp"
#include "network/bedrock/BatchCodec.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <deque>
#include <memory>
#include <vector>

namespace {
    using namespace perlin;
    using testing::ElementsAre;

    struct Sent {
        uint32_t id = 0;
        std::vector<uint8_t> body;

        template <class P> P As() const {
            EXPECT_EQ(id, P::kId);
            P packet;
            net::ReadStream stream(body.data(), body.size());
            EXPECT_TRUE(proto::Read(stream, packet) && stream.remaining() == 0);
            return packet;
        }
    };

    // Both directions of a connection, as the bytes that a server gets and sends.
    struct Wire {
        BatchCodec codec;
        std::vector<Sent> sent;
        std::deque<std::vector<uint8_t>> incoming;
        bool connected = true;

        template <class P> void Answer(const P& packet) {
            const auto body = net::Encode(packet);
            std::vector<uint8_t> content;
            BatchCodec::AppendPacket(content, P::kId, body);
            incoming.push_back(codec.Seal(content));
        }

        void Receive(std::vector<uint8_t> batch) {
            const auto offset = codec.Open(batch, nullptr);
            ASSERT_TRUE(offset.has_value()) << offset.error();
            const std::span content(batch.data() + *offset, batch.size() - *offset);
            EXPECT_TRUE(BatchCodec::Split(content, [&](uint32_t id, std::span<const uint8_t> body) {
                sent.push_back({id, {body.begin(), body.end()}});
                Play(sent.back());
            }));
        }

        void Play(const Sent& packet) {
            if (packet.id == proto::RequestNetworkSettingsPacket::kId) {
                proto::NetworkSettingsPacket settings;
                settings.compressionThreshold = 256;
                Answer(settings);
                codec.EnableCompression(256);
            } else if (packet.id == proto::LoginPacket::kId) {
                Answer(proto::PlayStatusPacket{.status = proto::PlayStatusPacketStatus::LoginSuccess});
                Answer(proto::ResourcePacksInfoPacket{});
            } else if (packet.id == proto::ResourcePackClientResponsePacket::kId) {
                using Status = proto::ResourcePackClientResponsePacketResponseStatus;
                const auto status = packet.As<proto::ResourcePackClientResponsePacket>().responseStatus;
                if (status == Status::HaveAllPacks)
                    Answer(proto::ResourcePackStackPacket{});
                else if (status == Status::Completed)
                    StartGame();
            }
        }

        void StartGame() {
            proto::StartGamePacket start;
            start.entityId = start.runtimeEntityId = 7;
            start.playerPosition = {0.5f, 65.62001f, 0.5f};
            start.currentTick = 100;
            Answer(start);
        }

        void PlayerSpawn() {
            Answer(proto::PlayStatusPacket{.status = proto::PlayStatusPacketStatus::PlayerSpawn});
        }

        std::vector<uint32_t> TakeIds() {
            std::vector<uint32_t> ids;
            for (const auto& packet : std::exchange(sent, {}))
                ids.push_back(packet.id);
            return ids;
        }
    };

    class ServerTransport final : public Transport {
    public:
        explicit ServerTransport(Wire& wire) : wire(wire) {}

        void Disconnect() override {
            wire.connected = false;
        }
        bool SendReliable(const std::vector<uint8_t>& data) override {
            wire.Receive(data);
            return true;
        }
        bool SendUnreliable(const std::vector<uint8_t>& data) override {
            return SendReliable(data);
        }
        bool TryReceive(std::vector<uint8_t>& out) override {
            if (wire.incoming.empty())
                return false;
            out = std::move(wire.incoming.front());
            wire.incoming.pop_front();
            return true;
        }
        bool IsConnected() const override {
            return wire.connected;
        }
        std::string LastError() const override {
            return {};
        }
        const NetherNetServerInfo& Info() const override {
            return info;
        }

    private:
        Wire& wire;
        NetherNetServerInfo info{.protocol = kBedrockProtocol, .version = kBedrockVersion};
    };

    struct Join {
        Wire wire;
        bedrock::GameSession session;
        Input input;
        Options options;
        InputManager controls{input, options};
        Camera camera;
        BlockLibrary blocks;
        LocalPlayer player;

        explicit Join(int radius = 16) {
            session.SetInjectedTransport(std::make_unique<ServerTransport>(wire));
            session.Loading().SetChunkRadius(radius);
            EXPECT_TRUE(session.Connect("server.test", 19132));
        }

        void Tick(int count = 1) {
            for (int i = 0; i < count; ++i) {
                session.Update();
                player.Update(session, controls, camera, blocks, 0.0501f);
                session.FlushPackets();
            }
        }

        void LoadTerrain() {
            for (int z = -1; z <= 0; ++z)
                for (int x = -1; x <= 0; ++x) {
                    session.NetLevel().EnsureChunk(x, z, true);
                    MovementProtocolTestAccess::SettleColumn(session, x, z);
                    session.NetLevel().MarkComplete(x, z);
                }
        }
    };

    proto::ItemV4 Stick(uint16_t count) {
        proto::ItemV4 item;
        item.networkId = 320;
        item.count = count;
        item.extra = proto::ItemExtraDataWithoutBlockingTick{};
        return item;
    }

    constexpr auto kInput = proto::PlayerAuthInputPacket::kId;
    constexpr auto kInteract = proto::InteractPacket::kId;
    constexpr auto kEquipment = proto::MobEquipmentPacket::kId;
    constexpr auto kInitialized = proto::SetLocalPlayerAsInitializedPacket::kId;
    constexpr auto kLoadingScreen = proto::ServerboundLoadingScreenPacket::kId;
    constexpr auto kRadius = proto::RequestChunkRadiusPacket::kId;
}

namespace perlin::test {
    TEST(JoinSequence, UpToTheWorld) {
        Join join;
        const auto& sent = join.wire.sent;
        ASSERT_EQ(sent.size(), 7u);
        EXPECT_EQ(sent[0].As<proto::RequestNetworkSettingsPacket>().clientProtocol, kBedrockProtocol);
        EXPECT_EQ(sent[1].id, proto::LoginPacket::kId) << "the network settings are answered with the login";
        EXPECT_EQ(sent[2].As<proto::ClientCacheStatusPacket>().enabled, BlobCache::Instance().Usable());

        using Status = proto::ResourcePackClientResponsePacketResponseStatus;
        EXPECT_EQ(sent[3].As<proto::ResourcePackClientResponsePacket>().responseStatus, Status::HaveAllPacks);
        EXPECT_EQ(sent[4].As<proto::ResourcePackClientResponsePacket>().responseStatus, Status::Completed);

        const auto radius = sent[5].As<proto::RequestChunkRadiusPacket>();
        EXPECT_EQ(radius.chunkRadius, 2);
        EXPECT_EQ(radius.maxRadius, 28) << "no device announces more than 28 chunks";
        const auto screen = sent[6].As<proto::ServerboundLoadingScreenPacket>();
        EXPECT_EQ(screen.type, 1);
        EXPECT_FALSE(screen.loadingScreenId) << "the first loading screen has no id";
    }

    TEST(JoinSequence, RemoteSpawnStartsSmallAndAcknowledgesBeforeTerrain) {
        Join join(128);
        const auto initialRadius = join.wire.sent[5].As<proto::RequestChunkRadiusPacket>();
        EXPECT_EQ(initialRadius.chunkRadius, 2);
        EXPECT_EQ(initialRadius.maxRadius, 28);
        join.wire.sent.clear();

        join.wire.PlayerSpawn();
        join.Tick();
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kInitialized, kLoadingScreen, kInput));
        EXPECT_TRUE(join.session.Loading().initializedSent);
        EXPECT_FALSE(join.session.Loading().Initialized());

        join.LoadTerrain();
        join.Tick();
        ASSERT_TRUE(join.session.Loading().Initialized());
        ASSERT_THAT(join.wire.sent, testing::SizeIs(2));
        EXPECT_EQ(join.wire.sent[0].As<proto::RequestChunkRadiusPacket>().chunkRadius, 96);
        EXPECT_EQ(join.wire.sent[1].id, kInput);
    }

    TEST(JoinSequence, SpawnWithAnEmptyHand) {
        Join join;
        join.wire.sent.clear();
        join.Tick(2);
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre()) << "nothing moves before the player spawns";

        join.wire.PlayerSpawn();
        join.Tick(2);
        ASSERT_THAT(join.wire.sent, testing::SizeIs(4)) << "the player moves behind the loading screen";
        EXPECT_EQ(join.wire.sent[0].As<proto::SetLocalPlayerAsInitializedPacket>().runtimeEntityId, 7u);
        EXPECT_EQ(join.wire.sent[1].As<proto::ServerboundLoadingScreenPacket>().type, 2);
        const auto first = join.wire.sent[2].As<proto::PlayerAuthInputPacket>();
        const auto second = join.wire.sent[3].As<proto::PlayerAuthInputPacket>();
        EXPECT_EQ(first.tick, 3u) << "the player counts the ticks since StartGame, not those of the server";
        EXPECT_EQ(second.tick, 4u);
        EXPECT_FLOAT_EQ(first.position.y, 65.62001f + 1.62001f) << "the player stands on the start position";
        EXPECT_EQ(second.position.y, first.position.y) << "nobody falls before the world is there";
        EXPECT_EQ(second.playMode, proto::PlayerAuthInputPacketPlayMode::Normal);

        join.wire.sent.clear();
        join.LoadTerrain();
        join.Tick();
        ASSERT_THAT(join.wire.sent, testing::SizeIs(2));
        EXPECT_EQ(join.wire.sent[0].As<proto::RequestChunkRadiusPacket>().chunkRadius, 16);
        EXPECT_EQ(join.wire.sent[1].As<proto::PlayerAuthInputPacket>().playMode,
                  proto::PlayerAuthInputPacketPlayMode::Screen);
    }

    TEST(JoinSequence, HeldItem) {
        Join join;
        join.wire.sent.clear();
        MovementProtocolTestAccess::Stock(join.session, 0, Stick(3));
        join.wire.PlayerSpawn();
        join.Tick(2);
        ASSERT_THAT(join.wire.sent, testing::SizeIs(6));
        EXPECT_EQ(join.wire.sent[0].id, kInitialized);
        EXPECT_EQ(join.wire.sent[1].id, kLoadingScreen);
        const auto pointed = join.wire.sent[2].As<proto::InteractPacket>();
        EXPECT_EQ(pointed.actionId, proto::InteractPacketActionId::MouseOverEntity);
        EXPECT_EQ(pointed.targetEntityId, 0u);
        EXPECT_FALSE(pointed.position);
        const auto held = join.wire.sent[3].As<proto::MobEquipmentPacket>();
        EXPECT_EQ(held.runtimeEntityId, 7u);
        EXPECT_EQ(held.item.networkId, 320);
        EXPECT_EQ(held.item.count, 3);
        EXPECT_FALSE(held.item.hasStackId);
        EXPECT_EQ(held.windowId, proto::WindowID::Inventory);
        EXPECT_EQ(join.wire.sent[4].id, kInput);
        EXPECT_EQ(join.wire.sent[5].id, kInput) << "an item is told once";

        join.wire.sent.clear();
        MovementProtocolTestAccess::Stock(join.session, 0, Stick(2));
        join.Tick();
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kEquipment, kInput)) << "a new count is told";

        join.session.Inventory().SelectHotbarSlot(5);
        join.Tick();
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kEquipment, kInteract, kInput));
        join.session.Inventory().SelectHotbarSlot(5);
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre()) << "the slot did not change";
    }

    TEST(JoinSequence, PointedEntity) {
        Join join;
        join.wire.PlayerSpawn();
        join.Tick();
        join.wire.sent.clear();

        join.session.Actions().PointAt(9, {1, 2, 3});
        join.Tick();
        ASSERT_THAT(join.wire.sent, testing::SizeIs(2));
        const auto over = join.wire.sent[0].As<proto::InteractPacket>();
        EXPECT_EQ(over.targetEntityId, 9u);
        ASSERT_TRUE(over.position);
        EXPECT_EQ(over.position->y, 2);
        join.wire.sent.clear();
        join.session.Actions().PointAt(9, {1, 2.5f, 3});
        join.Tick();
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kInput)) << "a moving target is told once";
        join.session.Actions().PointAt(0, {});
        join.Tick();
        ASSERT_THAT(join.wire.sent, testing::SizeIs(2));
        EXPECT_EQ(join.wire.sent[0].As<proto::InteractPacket>().targetEntityId, 0u);
    }

    TEST(JoinSequence, RespawnKeepsTheNegotiatedRadiusWhileTerrainStreams) {
        Join join;
        join.LoadTerrain();
        join.wire.PlayerSpawn();
        join.Tick(2);
        ASSERT_TRUE(join.session.Loading().Initialized());
        join.wire.sent.clear();

        join.session.NetLevel().Clear();
        join.wire.PlayerSpawn();
        join.Tick(2);
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kInput, kInput));
    }

    TEST(JoinSequence, AnotherSpawnAndAnotherWorld) {
        Join join;
        join.wire.PlayerSpawn();
        join.Tick();
        join.LoadTerrain();
        join.Tick();
        join.wire.sent.clear();

        join.wire.PlayerSpawn();
        join.Tick(2);
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kInput, kInput))
            << "a world is acknowledged once, however often the player spawns in it";

        join.wire.StartGame();
        join.Tick();
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kRadius, kLoadingScreen));
        join.LoadTerrain();
        join.wire.PlayerSpawn();
        join.Tick(2);
        EXPECT_THAT(join.wire.TakeIds(), ElementsAre(kInitialized, kLoadingScreen, kInput, kRadius, kInput));
    }
}
