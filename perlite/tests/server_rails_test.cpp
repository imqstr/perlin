#include "test_util.hpp"

#include "support/LoopbackClient.hpp"

#include "network/session/Session.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <filesystem>

using namespace perlin::server;
using perlin::BlockRegistry;
using namespace perlin::server::testclient;
using bedrock::Blocks;
using bedrock::IVec3;

int main() {
    const auto temp =
        std::filesystem::temp_directory_path() /
        ("perlite_rails_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ServerConfig config;
    config.gameMode = 0;
    config.generator = "flat";
    config.loopbackOnly = true;
    config.nethernet = false;
    config.viewDistance = 2;
    config.dataDir = temp.string();
    config.worldStorage = "none";
    std::filesystem::create_directories(temp);
    Server server(config);
    std::string error;
    if (!server.Start(error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    Client client(server, "Rails");
    Join(client, 2);
    client.Send(proto::SetLocalPlayerAsInitializedPacket{});
    client.Settle(10);
    Session* player = server.players.FindByName(client.name);
    CHECK(player && player->InGame());
    if (!player || !player->InGame())
        return 1;
    server.dimensions.World(kOverworld).Load({0, 0});
    server.dimensions.World(kOverworld).Load({1, 0});

    const Blocks& blocks = Blocks::Get();
    const uint16_t stone = blocks.Id("minecraft:stone");
    const auto get = [&](IVec3 pos) {
        return server.dimensions.BlockAt({0, pos.x, pos.y, pos.z});
    };
    const auto set = [&](IVec3 pos, uint16_t block) {
        server.blocks.Write({0, pos.x, pos.y, pos.z}, block);
    };
    const auto shape = [&](IVec3 pos) {
        return blocks.Int(get(pos), "rail_direction");
    };
    const auto place = [&](IVec3 pos, const char* name = "minecraft:rail", float yaw = 0.0f) {
        const CatalogItem* item = BlockCatalog::Instance().ItemByName(name);
        CHECK(item != nullptr);
        if (!item)
            return;
        const auto support = pos.Down();
        set(support, stone);
        player->Teleport(pos.x + 0.5, pos.y + 1.62, pos.z + 2.5, yaw, 0.0f);
        player->Inventory().selected = 0;
        player->Inventory().main[0] = player->Inventory().MakeStack(item->networkId, 2);
        CHECK(server.placement.Place(*player, {kOverworld, support.x, support.y, support.z}, 1, 0.5));
        CHECK(player->Inventory().Held().count == 1);
        CHECK(blocks.NameIs(get(pos), name));
    };

    const IVec3 isolated{5, 80, 5};
    place(isolated);
    place(isolated.Up(4), "minecraft:rail", 90.0f);
    CHECK(shape(isolated) == 0);
    CHECK(shape(isolated.Up(4)) == 0);

    constexpr IVec3 north{0, 0, -1}, east{1, 0, 0}, south{0, 0, 1}, west{-1, 0, 0};
    const IVec3 border{15, 90, 5};
    place(border);
    place(border + east);
    CHECK(shape(border) == 1);
    CHECK(shape(border + east) == 1);
    client.Settle(20);
    client.Take<proto::UpdateBlockPacket>();
    place(border + south);
    CHECK(shape(border) == 6);
    CHECK(shape(border + south) == 0);
    client.Settle(5);
    const auto packets = client.Take<proto::UpdateBlockPacket>();
    const int32_t curveHash = BlockRegistry::Instance().Hash(get(border));
    CHECK(std::ranges::any_of(packets, [&](const auto& packet) {
        return packet.position.x == border.x && packet.position.y == border.y &&
               packet.position.z == border.z && packet.layer == 0 &&
               static_cast<int32_t>(packet.blockRuntimeId) == curveHash;
    }));
    CHECK(server.breaking.Break(*player, {kOverworld, border.x + 1, border.y, border.z}));
    CHECK(get(border + east) == BlockRegistry::kAir);
    CHECK(shape(border) == 0);

    const IVec3 corner{7, 100, 7};
    int curve = 7;
    for (const auto& [first, second] :
         {std::pair{south, west}, std::pair{north, west}, std::pair{north, east}}) {
        const auto centre = corner.Up((curve - 7) * 4);
        place(centre + first);
        place(centre + second);
        place(centre);
        CHECK(shape(centre) == curve);
        CHECK(shape(centre + first) == 0);
        CHECK(shape(centre + second) == 1);
        ++curve;
    }

    const IVec3 straight{7, 116, 7};
    place(straight);
    place(straight + south);
    place(straight + north);
    place(straight + east, "minecraft:rail", 0.0f);
    CHECK(shape(straight) == 0);
    CHECK(shape(straight + east) == 0);

    int height = 124;
    for (const char* name :
         {"minecraft:golden_rail", "minecraft:detector_rail", "minecraft:activator_rail"}) {
        const IVec3 centre{7, height, 7};
        place(centre + south);
        place(centre + east);
        place(centre, name);
        CHECK(shape(centre) == 1);

        const IVec3 existing = centre + IVec3{4, 0, 0};
        place(existing + south);
        set(existing.Down(), stone);
        set(existing, blocks.IdWith(name, {{"rail_direction", int32_t(0)}, {"rail_data_bit", true}}));
        CHECK(shape(existing) == 0 && blocks.Flag(get(existing), "rail_data_bit"));
        place(existing + east);
        CHECK(shape(existing) == 1 && blocks.Flag(get(existing), "rail_data_bit"));
        height += 4;
    }

    int slope = 2;
    for (const auto& offset : {east, west, north, south}) {
        const IVec3 lower{7, 144 + (slope - 2) * 4, 7};
        const IVec3 upper = (lower + offset).Up();
        if (slope % 2 == 0) {
            place(lower);
            place(upper);
        } else {
            place(upper);
            place(lower);
        }
        CHECK(shape(lower) == slope);
        CHECK(shape(upper) == (slope < 4 ? 1 : 0));
        client.Settle(3);
        CHECK(shape(lower) == slope);
        switch (slope) {
        case 2:
            set(upper, BlockRegistry::kAir);
            CHECK(shape(lower) == 1);
            break;
        case 3:
            set(upper.Down(), BlockRegistry::kAir);
            client.Settle(3);
            CHECK(get(lower) == BlockRegistry::kAir);
            CHECK(get(upper) == BlockRegistry::kAir);
            break;
        case 4:
            set(lower.Down(), BlockRegistry::kAir);
            client.Settle(3);
            CHECK(get(lower) == BlockRegistry::kAir);
            CHECK(shape(upper) == 0);
            break;
        case 5:
            set(upper, BlockRegistry::kAir);
            CHECK(shape(lower) == 0);
            break;
        }
        ++slope;
    }

    const IVec3 unsupported{7, 164, 7};
    set((unsupported + east).Up(), blocks.Id("minecraft:rail"));
    place(unsupported);
    CHECK(shape(unsupported) == 0);
    client.Settle(3);
    CHECK(get((unsupported + east).Up()) == BlockRegistry::kAir);
    CHECK(shape(unsupported) == 0);

    server.Stop();
    std::filesystem::remove_all(temp);
    return g_failed ? 1 : 0;
}
