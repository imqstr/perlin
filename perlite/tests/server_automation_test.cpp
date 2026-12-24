#include "test_util.hpp"
#include "support/LoopbackClient.hpp"
#include "network/session/Session.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/level/storage/WorldStorage.hpp"
#include "support/Actors.hpp"
#include "world/actor/component/ImpactDamage.hpp"
#include "world/actor/component/PrimedTnt.hpp"
#include "world/actor/component/Projectile.hpp"
#include <filesystem>
#include <numeric>
#include <algorithm>
#include <array>

using namespace perlin::server;
using perlin::BlockRegistry;
using perlin::StateList;
using perlin::BlockNetworkHash;
using namespace perlin::server::testactors;
using namespace perlin::server::testclient;
namespace fs = std::filesystem;

namespace {
    uint16_t state(const std::string& name, StateList states) {
        const auto hash = BlockNetworkHash("minecraft:" + name, states);
        CHECK(BlockCatalog::Instance().KnownHash(hash));
        return BlockCatalog::Instance().RegistryId(hash);
    }
    uint16_t block(const std::string& name) {
        return BlockCatalog::Instance().DefaultBlock("minecraft:" + name);
    }
    bool bit(Server& s, int x, int y, int z, const std::string& key) {
        for (const auto& [name, value] : BlockRegistry::Instance().States(s.dimensions.BlockAt({0, x, y, z})))
            if (name == key) {
                if (const auto* b = std::get_if<bool>(&value))
                    return *b;
                if (const auto* n = std::get_if<int32_t>(&value))
                    return *n != 0;
            }
        CHECK(false);
        return false;
    }
    int count(const std::vector<ItemStack>& slots, int16_t id) {
        int n = 0;
        for (const auto& s : slots)
            if (s.networkId == id)
                n += s.count;
        return n;
    }
    void open(Server& s, Session& a, int x, int y, int z, int slots) {
        CHECK(s.blockUse.Use(a, {kOverworld, x, y, z}));
        CHECK(a.Inventory().container.size() == static_cast<size_t>(slots));
    }
    void put(Server& s, Session& a, int slot, const ItemStack& stack) {
        if (static_cast<size_t>(slot) >= a.Inventory().container.size()) {
            CHECK(false);
            return;
        }
        a.Inventory().container[static_cast<size_t>(slot)] = stack;
        s.windows.Sync(a);
    }
    void ticks(Server& s, int n) {
        while (n-- > 0)
            s.Tick();
    }
    ServerConfig config(const fs::path& dir) {
        ServerConfig c;
        c.gameMode = 0;
        c.generator = "flat";
        c.loopbackOnly = true;
        c.worldStorage = "leveldb";
        c.viewDistance = 2;
        c.dataDir = dir.string();
        c.levelName = "Automation";
        c.seed = 42;
        c.randomSeed = false;
        return c;
    }
}

int main() {
    const auto dir = fs::temp_directory_path() / "perlite_automation_regression";
    fs::remove_all(dir);
    fs::create_directories(dir);
    int16_t diamond = 0;
    {
        Server s(config(dir));
        std::string error;
        CHECK(s.Start(error));
        Client client(s, "Automation");
        Join(client, 2);
        client.Send(proto::SetLocalPlayerAsInitializedPacket{});
        client.Settle(10);
        auto* player = s.players.FindByName("Automation");
        CHECK(player && player->InGame());
        if (!player)
            return 1;
        auto& a = *player;
        auto& catalog = BlockCatalog::Instance();
        const auto* d = catalog.ItemByName("minecraft:diamond");
        const auto* coal = catalog.ItemByName("minecraft:coal");
        const auto* ore = catalog.ItemByName("minecraft:raw_iron");
        const auto* arrow = catalog.ItemByName("minecraft:arrow");
        CHECK(d && coal && ore && arrow);
        if (!d || !coal || !ore || !arrow)
            return 1;
        diamond = d->networkId;
        auto tagged = a.Inventory().MakeStack(diamond, 10);
        tagged.name = "automation regression";
        s.dimensions.World(kOverworld).Load({0, 0});
        s.dimensions.World(kOverworld).Load({1, 0});
        ticks(s, 2);
        a.Teleport(6.5, 81.62, 6.5);
        const auto hopper = state("hopper", {{"facing_direction", int32_t(0)}, {"toggle_bit", false}});
        const auto dropper = state("dropper", {{"facing_direction", int32_t(5)}, {"triggered_bit", false}});
        const auto dispenser =
            state("dispenser", {{"facing_direction", int32_t(5)}, {"triggered_bit", false}});
        auto set = [&](int x, int y, int z, uint16_t id) {
            s.blocks.Write({0, x, y, z}, id);
        };
        set(5, 81, 5, block("chest"));
        set(5, 79, 5, block("chest"));
        set(5, 80, 5, hopper);
        open(s, a, 5, 81, 5, 27);
        put(s, a, 0, tagged);
        s.windows.Close(a);
        open(s, a, 5, 79, 5, 27);
        ticks(s, 24);
        client.Drain();
        CHECK(count(a.Inventory().container, diamond) == 2);
        CHECK(a.Inventory().container[0].name == tagged.name);
        const auto content = client.Take<proto::InventoryContentPacket>();
        CHECK(std::ranges::any_of(content, [](const auto& p) {
            return p.container.containerId == proto::ContainerSlotType::Container && p.input.size() == 27;
        }));
        s.windows.Close(a);
        open(s, a, 5, 81, 5, 27);
        CHECK(count(a.Inventory().container, diamond) == 7);
        s.windows.Close(a);
        open(s, a, 5, 80, 5, 5);
        CHECK(count(a.Inventory().container, diamond) == 1);
        // Window packets are buffered until the next server tick.
        set(6, 80, 5, block("redstone_block"));
        client.Settle(1);
        const auto windows = client.Take<proto::ContainerOpenPacket>();
        CHECK(std::ranges::any_of(windows, [](const auto& p) {
            return p.windowType == proto::WindowType::Hopper;
        }));
        ticks(s, 24);
        CHECK(bit(s, 5, 80, 5, "toggle_bit"));
        CHECK(count(a.Inventory().container, diamond) == 1);
        s.windows.Close(a);
        open(s, a, 5, 81, 5, 27);
        CHECK(count(a.Inventory().container, diamond) == 7);
        s.windows.Close(a);
        set(6, 80, 5, 0);
        ticks(s, 24);
        CHECK(!bit(s, 5, 80, 5, "toggle_bit"));
        open(s, a, 5, 79, 5, 27);
        CHECK(count(a.Inventory().container, diamond) == 5);
        s.windows.Close(a);
        // Lock again, then verify a real stack request to the hopper's five slots.
        set(6, 80, 5, block("redstone_block"));
        ticks(s, 2);
        open(s, a, 5, 80, 5, 5);
        a.Inventory().main[0] = a.Inventory().MakeStack(coal->networkId, 4);
        proto::ItemStackRequestPacket request;
        proto::ItemStackRequest req;
        req.requestId = 101;
        proto::ItemStackRequestActionsEntry move;
        move.typeId = proto::ItemStackRequestActionsEntryTypeId::Place;
        move.count = 2;
        move.source.slotType.containerId = proto::ContainerSlotType::HotbarAndInventory;
        move.source.slot = 0;
        move.source.stackId = a.Inventory().main[0].stackId;
        move.destination.slotType.containerId = proto::ContainerSlotType::Container;
        move.destination.slot = 4;
        move.destination.stackId = 0;
        req.actions.push_back(move);
        request.requests.push_back(req);
        client.Send(request);
        client.Settle(4);
        CHECK(a.Inventory().main[0].count == 2);
        CHECK(a.Inventory().container[4].count == 2);
        s.windows.Close(a);
        // Hopper pickup of a loose stack.
        set(9, 80, 5, hopper);
        set(9, 79, 5, block("chest"));
        auto loose = a.Inventory().MakeStack(diamond, 4);
        s.items.Spawn(loose, {0, 9.5, 81.0, 5.5, 0, 0, 0}, 40);
        ticks(s, 12);
        open(s, a, 9, 80, 5, 5);
        CHECK(count(a.Inventory().container, diamond) + 0 >= 1);
        s.windows.Close(a);
        // Dropper cross-chunk insertion, one item per redstone rising edge, no loss when full.
        a.Teleport(15.5, 81.62, 5.5);
        set(15, 80, 5, dropper);
        set(16, 80, 5, block("chest"));
        open(s, a, 15, 80, 5, 9);
        auto five = tagged;
        five.count = 5;
        put(s, a, 3, five);
        s.windows.Close(a);
        set(15, 79, 5, block("redstone_block"));
        ticks(s, 16);
        CHECK(bit(s, 15, 80, 5, "triggered_bit"));
        open(s, a, 16, 80, 5, 27);
        CHECK(count(a.Inventory().container, diamond) == 1);
        CHECK(a.Inventory().container[0].name == tagged.name);
        s.windows.Close(a);
        set(15, 79, 5, 0);
        ticks(s, 2);
        set(15, 79, 5, block("redstone_block"));
        ticks(s, 12);
        open(s, a, 16, 80, 5, 27);
        CHECK(count(a.Inventory().container, diamond) == 2);
        for (auto& slot : a.Inventory().container)
            slot = a.Inventory().MakeStack(coal->networkId, 64);
        s.windows.Sync(a);
        s.windows.Close(a);
        set(15, 79, 5, 0);
        ticks(s, 2);
        set(15, 79, 5, block("redstone_block"));
        ticks(s, 12);
        open(s, a, 15, 80, 5, 9);
        CHECK(count(a.Inventory().container, diamond) == 3);
        s.windows.Close(a);
        // A dispenser fires projectiles instead of spawning a dropped arrow stack.
        set(15, 82, 5, dispenser);
        set(16, 82, 5, 0);
        open(s, a, 15, 82, 5, 9);
        put(s, a, 0, a.Inventory().MakeStack(arrow->networkId, 2));
        s.windows.Close(a);
        set(15, 83, 5, block("redstone_block"));
        ticks(s, 6);
        open(s, a, 15, 82, 5, 9);
        CHECK(count(a.Inventory().container, arrow->networkId) == 1);
        s.windows.Close(a);
        CHECK((anyActor<actor::Projectile, actor::ImpactDamage>(s.actors.In(0))));
        // Dispenser bucket replacement, source pickup, spawn eggs and tool wear.
        const auto* waterBucket = catalog.ItemByName("minecraft:water_bucket");
        const auto* bucket = catalog.ItemByName("minecraft:bucket");
        const auto* cowEgg = catalog.ItemByName("minecraft:cow_spawn_egg");
        const auto* flint = catalog.ItemByName("minecraft:flint_and_steel");
        const auto* lavaBucket = catalog.ItemByName("minecraft:lava_bucket");
        CHECK(waterBucket && bucket && cowEgg && flint && lavaBucket);
        if (!waterBucket || !bucket || !cowEgg || !flint || !lavaBucket)
            return 1;
        // Isolate each front block so the fluid cannot flow away during the probe.
        const auto setup = [&](int y, int z, int16_t item, int n, uint16_t front) {
            a.Teleport(15.5, y + 1.62, z + .5);
            set(15, y, z, dispenser);
            set(15, y + 1, z, 0);
            set(16, y, z, front);
            for (const auto& o :
                 std::array<std::array<int, 3>, 4>{{{0, -1, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}}})
                set(16 + o[0], y + o[1], z + o[2], block("stone"));
            open(s, a, 15, y, z, 9);
            put(s, a, 0, a.Inventory().MakeStack(item, n));
            s.windows.Close(a);
        };
        const auto pulse = [&](int y, int z) {
            set(15, y + 1, z, block("redstone_block"));
            ticks(s, 8);
        };
        setup(90, 5, waterBucket->networkId, 1, 0);
        pulse(90, 5);
        open(s, a, 15, 90, 5, 9);
        CHECK(count(a.Inventory().container, bucket->networkId) == 1);
        CHECK(BlockRegistry::Instance().Name(s.dimensions.BlockAt({0, 16, 90, 5})) == "minecraft:water");
        s.windows.Close(a);
        set(15, 91, 5, 0);
        ticks(s, 2);
        open(s, a, 15, 90, 5, 9);
        put(s, a, 0, a.Inventory().MakeStack(bucket->networkId, 2));
        s.windows.Close(a);
        pulse(90, 5);
        open(s, a, 15, 90, 5, 9);
        CHECK(count(a.Inventory().container, bucket->networkId) == 1);
        CHECK(count(a.Inventory().container, waterBucket->networkId) == 1);
        CHECK(s.dimensions.BlockAt({0, 16, 90, 5}) == 0);
        s.windows.Close(a);
        setup(90, 10, cowEgg->networkId, 1, 0);
        pulse(90, 10);
        open(s, a, 15, 90, 10, 9);
        CHECK(a.Inventory().container[0].Empty());
        s.windows.Close(a);
        CHECK(std::ranges::any_of(s.actors.In(0).All(), [](const auto& m) {
            return isType(m, "minecraft:cow");
        }));
        const auto cows = std::ranges::count_if(s.actors.In(0).All(), [](const auto& m) {
            return isType(m, "minecraft:cow");
        });
        a.Inventory().main[0] = a.Inventory().MakeStack(cowEgg->networkId, 2);
        a.Inventory().selected = 0;
        set(14, 89, 10, block("stone"));
        CHECK(s.placement.Place(a, {kOverworld, 14, 89, 10}, 1, 1));
        CHECK(a.Inventory().main[0].count == 1);
        CHECK(std::ranges::count_if(s.actors.In(0).All(), [](const auto& m) {
                  return isType(m, "minecraft:cow");
              }) == cows + 1);
        setup(95, 5, flint->networkId, 1, 0);
        pulse(95, 5);
        open(s, a, 15, 95, 5, 9);
        CHECK(count(a.Inventory().container, flint->networkId) == 1);
        CHECK(a.Inventory().container[0].damage == 1);
        s.windows.Close(a);
        CHECK(BlockRegistry::Instance().Name(s.dimensions.BlockAt({0, 16, 95, 5})) == "minecraft:fire");
        setup(95, 10, lavaBucket->networkId, 1, block("stone"));
        pulse(95, 10);
        open(s, a, 15, 95, 10, 9);
        CHECK(a.Inventory().container[0].Empty());
        s.windows.Close(a);
        CHECK(BlockRegistry::Instance().Name(s.dimensions.BlockAt({0, 16, 95, 10})) == "minecraft:stone");
        CHECK(std::ranges::any_of(droppedItems(s), [&](const auto& e) {
            return e.stack.networkId == lavaBucket->networkId;
        }));
        // Live-world redstone ignition and openable state transitions.
        set(10, 94, 12, block("stone"));
        set(10, 95, 12, block("trapdoor"));
        set(11, 95, 12, block("redstone_block"));
        ticks(s, 2);
        CHECK(bit(s, 10, 95, 12, "open_bit"));
        set(11, 95, 12, 0);
        ticks(s, 2);
        CHECK(!bit(s, 10, 95, 12, "open_bit"));
        set(12, 94, 12, block("stone"));
        set(12, 95, 12, block("tnt"));
        set(13, 95, 12, block("redstone_block"));
        ticks(s, 2);
        CHECK(s.dimensions.BlockAt({0, 12, 95, 12}) == 0);
        CHECK(anyActor<actor::PrimedTnt>(s.actors.In(0)));
        a.Teleport(15.5, 81.62, 5.5);
        // Removing an occupied machine through a world edit drops its contents once, and does not resurrect old inventory.
        const auto before = droppedItems(s).size();
        set(15, 80, 5, 0);
        CHECK(droppedItems(s).size() == before + 1);
        set(15, 80, 5, dropper);
        open(s, a, 15, 80, 5, 9);
        CHECK(count(a.Inventory().container, diamond) == 0);
        put(s, a, 0, tagged);
        s.windows.Close(a);
        // Disable power and save the occupied machine for the restart check.
        set(15, 79, 5, 0);
        ticks(s, 1);
        s.saver.Save();
        client.endpoint->Close();
        ticks(s, 2);
        s.Stop();
    }
    {
        Server s(config(dir));
        std::string error;
        CHECK(s.Start(error));
        Client client(s, "Automation");
        Join(client, 2);
        client.Send(proto::SetLocalPlayerAsInitializedPacket{});
        client.Settle(10);
        auto* a = s.players.FindByName("Automation");
        CHECK(a);
        if (!a)
            return 1;
        a->Teleport(15.5, 81.62, 5.5);
        s.dimensions.World(kOverworld).Load({0, 0});
        s.dimensions.World(kOverworld).Load({1, 0});
        ticks(s, 2);
        open(s, *a, 15, 80, 5, 9);
        CHECK(count(a->Inventory().container, diamond) == 10);
        CHECK(a->Inventory().container[0].name == "automation regression");
        s.windows.Close(*a);
        a->Teleport(6.5, 81.62, 6.5);
        open(s, *a, 5, 80, 5, 5);
        CHECK(bit(s, 5, 80, 5, "toggle_bit"));
        CHECK(!a->Inventory().container[4].Empty());
        s.windows.Close(*a);
        client.endpoint->Close();
        ticks(s, 2);
        s.Stop();
    }
    fs::remove_all(dir);
    if (g_failed)
        return 1;
    std::printf("server_automation_test: ok\n");
    return 0;
}
