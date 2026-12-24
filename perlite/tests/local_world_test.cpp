// A client in the same process: whole packets, answers between two ticks, and chunks as fast as it reads.
#include "test_auth.hpp"
#include "test_util.hpp"

#include "perlite/LocalWorld.hpp"
#include "protocol/Packets.hpp"
#include "server/Server.hpp"
#include "util/ThreadPool.hpp"
#include "world/level/storage/LevelDb.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <thread>

using namespace perlin::server;
namespace proto = perlin::proto;
namespace net = perlin::net;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

namespace {
    struct Client {
        std::function<bool(perlin::Packet)> send;
        std::function<bool(perlin::Packet&)> receive;
        std::vector<perlin::Packet> seen;

        template <class P> void Send(const P& packet) {
            std::vector<uint8_t> body;
            net::EncodeChecked(packet, body);
            CHECK(send({P::kId, std::move(body)}));
        }
        void Read() {
            perlin::Packet packet;
            while (receive(packet))
                seen.push_back(std::move(packet));
        }
        long Count(uint32_t id) const {
            return std::ranges::count(seen, id, &perlin::Packet::id);
        }
        bool WaitFor(uint32_t id, long count = 1, std::chrono::milliseconds limit = 30s) {
            const auto deadline = Clock::now() + limit;
            for (Read(); Count(id) < count; Read()) {
                if (Clock::now() > deadline)
                    return false;
                std::this_thread::sleep_for(1ms);
            }
            return true;
        }
        void Join(int radius) {
            proto::RequestNetworkSettingsPacket settings;
            settings.clientProtocol = 2259;
            Send(settings);
            CHECK(WaitFor(proto::NetworkSettingsPacket::kId));
            const std::string header = testauth::B64Url(R"({"alg":"ES384","x5u":"key"})");
            const auto unsignedToken = [&](const std::string& payload) {
                return header + "." + testauth::B64Url(payload) + ".";
            };
            proto::LoginPacket login;
            login.protocolVersion = 2259;
            login.tokens.identity = "{\"AuthenticationType\":2,\"Token\":\"" +
                                    unsignedToken(R"({"cpk":"key","xname":"Solo"})") + "\"}";
            login.tokens.client = unsignedToken(R"({"ThirdPartyName":"Solo","SkinId":"s"})");
            Send(login);
            CHECK(WaitFor(proto::ResourcePacksInfoPacket::kId));
            using Status = proto::ResourcePackClientResponsePacketResponseStatus;
            proto::ResourcePackClientResponsePacket packs;
            packs.responseStatus = Status::HaveAllPacks;
            Send(packs);
            CHECK(WaitFor(proto::ResourcePackStackPacket::kId));
            packs.responseStatus = Status::Completed;
            Send(packs);
            CHECK(WaitFor(proto::StartGamePacket::kId));
            proto::RequestChunkRadiusPacket request;
            request.chunkRadius = radius;
            request.maxRadius = 128;
            Send(request);
        }
    };

    long ColumnsWithin(int radius) {
        long count = 0;
        for (int x = -radius; x <= radius; x++)
            for (int z = -radius; z <= radius; z++) {
                const int dx = std::max(0, std::abs(x) - 1), dz = std::max(0, std::abs(z) - 1);
                count += dx * dx + dz * dz < radius * radius;
            }
        return count;
    }

    // With one tick a second, only answers between the ticks can be quick.
    void AnswersBetweenTicks(const fs::path& dir) {
        ServerConfig config;
        config.dataDir = dir.string();
        config.generator = "flat";
        config.worldStorage = "none";
        config.loopbackOnly = config.hostPluginsProvided = true;
        config.nethernet = false;
        config.tickRate = 1;
        Server server(config);
        std::string error;
        CHECK(server.Start(error));
        std::thread loop([&] {
            server.Run();
        });
        const auto channel = server.Loopback().ConnectLocal();
        Client client{[&](perlin::Packet p) {
                          return channel->SendToServer(std::move(p));
                      },
                      [&](perlin::Packet& p) {
                          return channel->Receive(p);
                      },
                      {}};
        const auto began = Clock::now();
        client.Join(12);
        CHECK(client.WaitFor(proto::PlayStatusPacket::kId, 2)); // logged in, then spawned
        CHECK(Clock::now() - began < 2500ms);

        const uint32_t chunk = proto::LevelChunkPacket::kId;
        channel->SetChunkBacklog(1000);
        std::this_thread::sleep_for(300ms);
        client.Read();
        const long before = client.Count(chunk);
        std::this_thread::sleep_for(1500ms);
        client.Read();
        CHECK(client.Count(chunk) == before); // a client that is behind gets no more
        CHECK(before < ColumnsWithin(12));
        const auto deadline = Clock::now() + 30s;
        while (client.Count(chunk) < ColumnsWithin(12) && Clock::now() < deadline) {
            client.Read();
            channel->SetChunkBacklog(0);
            std::this_thread::sleep_for(1ms);
        }
        CHECK(client.Count(chunk) == ColumnsWithin(12));

        client.Send(proto::SetLocalPlayerAsInitializedPacket{});
        const auto left = Clock::now();
        channel->Leave();
        server.RequestStop();
        server.Wake();
        loop.join();
        CHECK(Clock::now() - left < 700ms);
        CHECK(!channel->SendToServer({}));
        server.Stop();
    }

    std::string ConfigFor(const std::string& folder) {
        return "{\"generator\":\"flat\",\"host_plugins\":[],\"level_name\":\"" + folder +
               "\",\"world_folder\":\"" + folder + "\"}";
    }

    void SavesAndReopens(const fs::path& dir, perlin::ThreadPool& workers) {
        float x[2]{};
        for (int visit = 0; visit < 2; visit++) {
            const auto world = std::make_shared<LocalWorld>();
            const auto transport = world->Connect();
            std::thread play([&] {
                std::vector<StartStep> steps;
                const auto started =
                    world->Start(dir.string(), ConfigFor("home"), workers, [&](StartStep step) {
                        steps.push_back(step);
                    });
                CHECK(started && steps.size() == 5 && std::ranges::is_sorted(steps));
                if (started) {
                    world->Play();
                    world->Close();
                }
            });
            CHECK(transport->Info().protocol == 2259); // waits for the start
            Client client{[&](perlin::Packet p) {
                              return transport->SendPacket(std::move(p));
                          },
                          [&](perlin::Packet& p) {
                              return transport->TryReceivePacket(p);
                          },
                          {}};
            client.Join(4);
            CHECK(client.WaitFor(proto::PlayStatusPacket::kId, 2));
            for (const auto& packet : client.seen)
                if (packet.id == proto::StartGamePacket::kId) {
                    proto::StartGamePacket start;
                    net::ReadStream stream(packet.body.data(), packet.body.size());
                    CHECK(proto::Read(stream, start));
                    x[visit] = start.playerPosition.x;
                }
            client.Send(proto::SetLocalPlayerAsInitializedPacket{});
            proto::MovePlayerPacket move;
            move.position = {x[visit] + 2, 0, 0.5f};
            for (const auto& packet : client.seen)
                if (packet.id == proto::StartGamePacket::kId) {
                    proto::StartGamePacket start;
                    net::ReadStream stream(packet.body.data(), packet.body.size());
                    CHECK(proto::Read(stream, start));
                    move.position.y = start.playerPosition.y;
                    move.position.z = start.playerPosition.z;
                }
            client.Send(move);
            world->Leave();
            play.join();
            CHECK(!transport->IsConnected());
        }
        CHECK(std::abs(x[1] - x[0] - 2) < 0.1f);
    }

    void LeavesWhileStarting(const fs::path& dir, perlin::ThreadPool& workers) {
        const auto world = std::make_shared<LocalWorld>();
        const auto transport = world->Connect();
        world->Leave();
        CHECK(!world->Start(dir.string(), ConfigFor("cancelled"), workers, {}));
        CHECK(transport->Info().protocol == 0 && !transport->LastError().empty());
        CHECK(!transport->IsConnected());
    }
}

int main() {
    const fs::path dir = fs::temp_directory_path() / "perlite_local_world_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    perlin::ThreadPool workers(2);
    PrepareWorlds({});
    AnswersBetweenTicks(dir);
    if (LevelDb::Available())
        SavesAndReopens(dir, workers);
    LeavesWhileStarting(dir, workers);
    fs::remove_all(dir);
    if (g_failed)
        return 1;
    std::puts("local_world_test ok");
}
