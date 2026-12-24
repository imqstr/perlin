#include "test_util.hpp"
#include "support/LoopbackClient.hpp"
#include "network/session/Session.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/storage/WorldStorage.hpp"
#include "support/Actors.hpp"
#include "world/actor/component/NoAi.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <chrono>

using namespace perlin::server;
using namespace perlin::server::testactors;
namespace nbt = perlin::nbt;
using perlin::BlockRegistry;
using perlin::StateList;
using perlin::BlockNetworkHash;
using namespace perlin::server::testclient;
namespace fs = std::filesystem;

namespace {
    ServerConfig config(const fs::path& dir) {
        ServerConfig c;
        c.gameMode = 0;
        c.generator = "flat";
        c.loopbackOnly = true;
        c.worldStorage = "leveldb";
        c.viewDistance = 2;
        c.dataDir = dir.string();
        c.levelName = "Portable";
        c.seed = 42;
        c.randomSeed = false;
        return c;
    }
    uint16_t block(const char* name) {
        return BlockCatalog::Instance().DefaultBlock(std::string("minecraft:") + name);
    }
    uint16_t state(const char* name, StateList states) {
        auto& c = BlockCatalog::Instance();
        auto hash = BlockNetworkHash(std::string("minecraft:") + name, states);
        CHECK(c.KnownHash(hash));
        return c.RegistryId(hash);
    }
    Session* join(Client& client) {
        Join(client, 2);
        client.Send(proto::SetLocalPlayerAsInitializedPacket{});
        client.Settle(6);
        auto* s = client.server.players.FindByName(client.name);
        CHECK(s && s->InGame());
        return s;
    }
    bool open(Server& s, Session& p, int x, int y, int z, size_t count) {
        bool ok = s.blockUse.Use(p, {kOverworld, x, y, z});
        CHECK(ok);
        CHECK(p.Inventory().container.size() == count);
        return ok && p.Inventory().container.size() == count;
    }
    int count(const std::vector<ItemStack>& items, int id) {
        int n = 0;
        for (const auto& i : items)
            if (i.networkId == id)
                n += i.count;
        return n;
    }
    void setSlot(Server& s, Session& p, int n, const ItemStack& item) {
        if (n < 0 || static_cast<size_t>(n) >= p.Inventory().container.size()) {
            CHECK(false);
            return;
        }
        p.Inventory().container[n] = item;
        s.windows.Sync(p);
    }
    bool move(Client& client, Session& p, int from, int to, proto::ContainerSlotType target) {
        const auto& src = p.Inventory().main[from];
        proto::ItemStackRequestPacket packet;
        proto::ItemStackRequest req;
        req.requestId = 747;
        proto::ItemStackRequestActionsEntry act;
        act.typeId = proto::ItemStackRequestActionsEntryTypeId::Place;
        act.count = 1;
        act.source.slotType.containerId = proto::ContainerSlotType::HotbarAndInventory;
        act.source.slot = from;
        act.source.stackId = src.stackId;
        act.destination.slotType.containerId = target;
        act.destination.slot = to;
        act.destination.stackId = 0;
        req.actions.push_back(act);
        packet.requests.push_back(req);
        client.Take<proto::ItemStackResponsePacket>();
        client.Send(packet);
        client.Settle(3);
        const auto replies = client.Take<proto::ItemStackResponsePacket>();
        for (const auto& r : replies)
            for (const auto& e : r.responses)
                if (e.requestId == 747)
                    return e.status == proto::ItemStackResponsesEntryStatus::Ok;
        CHECK(false);
        return false;
    }
}

int main() {
    const auto dir =
        fs::temp_directory_path() /
        ("perlite_portable_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    int16_t diamond = 0, boxId = 0, coalId = 0;
    {
        Server s(config(dir));
        std::string error;
        if (!s.Start(error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        Client a(s, "PortableA"), b(s, "PortableB");
        auto* p = join(a);
        auto* q = join(b);
        if (!p || !q)
            return 1;
        s.dimensions.World(kOverworld).Load({0, 0});
        s.dimensions.World(kOverworld).Load({1, 0});
        a.Settle(3);
        auto& catalog = BlockCatalog::Instance();
        const auto* d = catalog.ItemByName("minecraft:diamond");
        const auto* box = catalog.ItemByName("minecraft:purple_shulker_box");
        const auto* coal = catalog.ItemByName("minecraft:coal");
        CHECK(d && box && coal && box->block);
        if (!d || !box || !coal || !box->block)
            return 1;
        diamond = d->networkId;
        boxId = box->networkId;
        coalId = coal->networkId;
        auto tagged = p->Inventory().MakeStack(diamond, 5);
        tagged.name = "portable diamond";
        auto filled = p->Inventory().MakeStack(boxId, 1);
        filled.name = "travelling box";
        std::array<ItemStack, 27> initial{};
        initial[4] = tagged;
        nbt::Value n = nbt::Value::Make(nbt::Compound);
        n.Set("Items", ItemListToNbt(initial));
        n.SetInt("PerliteTestTag", 42);
        nbt::Write(n, nbt::Encoding::LittleEndian, filled.extraNbt);
        // Place a filled box, check contents, reject nested boxes over the actual stack-request path.
        p->Teleport(5.5, 81.62, 7.5);
        q->Teleport(7.5, 81.62, 7.5);
        s.blocks.Write({0, 5, 79, 5}, block("stone"));
        p->Inventory().main[0] = filled;
        p->Inventory().selected = 0;
        CHECK(s.placement.Place(*p, {kOverworld, 5, 79, 5}, 1, 0.5));
        CHECK(p->Inventory().main[0].Empty());
        CHECK(s.dimensions.BlockAt({0, 5, 80, 5}) == block("purple_shulker_box"));
        if (!open(s, *p, 5, 80, 5, 27))
            return 1;
        CHECK(p->Inventory().container[4].Same(tagged));
        CHECK(p->Inventory().container[4].count == 5);
        p->Inventory().main[1] = p->Inventory().MakeStack(boxId, 1);
        CHECK(!move(a, *p, 1, 0, proto::ContainerSlotType::Shulker));
        CHECK(p->Inventory().main[1].count == 1);
        CHECK(p->Inventory().container[0].Empty());
        p->Inventory().main[2] = p->Inventory().MakeStack(coalId, 1);
        CHECK(move(a, *p, 2, 0, proto::ContainerSlotType::Shulker));
        CHECK(p->Inventory().container[0].networkId == coalId);
        s.windows.Close(*p);
        s.blocks.Write({0, 5, 81, 5}, block("stone"));
        CHECK(!s.blockUse.Use(*p, {kOverworld, 5, 80, 5}));
        // Only what is in the half block that the lid needs keeps it shut.
        s.blocks.Write({0, 5, 81, 5},
                       state("oak_slab", {{"minecraft:vertical_half", std::string("bottom")}}));
        CHECK(!s.blockUse.Use(*p, {kOverworld, 5, 80, 5}));
        s.blocks.Write({0, 5, 81, 5}, state("oak_slab", {{"minecraft:vertical_half", std::string("top")}}));
        CHECK(open(s, *p, 5, 80, 5, 27));
        s.windows.Close(*p);
        s.blocks.Write({0, 5, 81, 5}, block("short_grass"));
        CHECK(open(s, *p, 5, 80, 5, 27));
        s.windows.Close(*p);
        s.blocks.Write({0, 5, 81, 5}, 0);
        // On breaking, one box drop, all contents and extra metadata retained; no separate content drops.
        const auto before = droppedItems(s).size();
        CHECK(s.breaking.Break(*p, {kOverworld, 5, 80, 5}));
        CHECK(droppedItems(s).size() == before + 1);
        if (droppedItems(s).size() != before + 1)
            return 1;
        auto drop = droppedItems(s).back().stack;
        CHECK(drop.networkId == boxId && drop.count == 1 && drop.name == filled.name);
        nbt::Value tag;
        CHECK(nbt::Read(drop.extraNbt, nbt::Encoding::LittleEndian, tag));
        CHECK(tag.Int("PerliteTestTag") == 42);
        std::array<ItemStack, 27> contents{};
        ItemListFromNbt(tag.Find("Items"), nullptr, contents);
        CHECK(contents[4].Same(tagged) && contents[4].count == 5);
        CHECK(contents[0].networkId == coalId);
        // Water in a cauldron takes the colour off and leaves everything else.
        const auto cauldron = [&](int level) {
            return state("cauldron",
                         {{"cauldron_liquid", std::string("water")}, {"fill_level", int32_t(level)}});
        };
        s.blocks.Write({0, 6, 79, 8}, cauldron(6));
        p->Inventory().main[0] = drop;
        CHECK(s.placement.Place(*p, {kOverworld, 6, 79, 8}, 1, 0.5));
        const ItemStack washed = p->Inventory().main[0];
        CHECK(washed.networkId == catalog.ItemByName("minecraft:undyed_shulker_box")->networkId);
        CHECK(washed.Same(drop.As(washed.networkId)));
        CHECK(s.dimensions.BlockAt({0, 6, 79, 8}) == cauldron(4));
        s.blocks.Write({0, 6, 79, 5}, block("stone"));
        p->Inventory().main[0] = drop;
        CHECK(s.placement.Place(*p, {kOverworld, 6, 79, 5}, 1, 0.5));
        if (!open(s, *p, 6, 80, 5, 27))
            return 1;
        CHECK(p->Inventory().container[4].Same(tagged));
        s.windows.Close(*p);
        // A piston breaks a box and leaves it with everything in it.
        const auto place = [&](int x, int z) {
            s.blocks.Write({0, x, 79, z}, block("stone"));
            s.blocks.Write({0, x, 80, z}, block("purple_shulker_box"));
            s.containers.Unpack({0, x, 80, z}, drop, 1);
        };
        const auto lastDrop = [&](size_t had) {
            CHECK(droppedItems(s).size() == had + 1);
            return droppedItems(s).size() > had ? droppedItems(s).back().stack : ItemStack{};
        };
        place(3, 2);
        s.blocks.Write({0, 2, 80, 2}, state("piston", {{"facing_direction", int32_t(4)}}));
        size_t had = droppedItems(s).size();
        s.blocks.Write({0, 1, 80, 2}, block("redstone_block"));
        a.Settle(6);
        CHECK(lastDrop(had).Same(drop));
        CHECK(BlockRegistry::Instance().Name(s.dimensions.BlockAt({0, 3, 80, 2})) ==
              "minecraft:piston_arm_collision");
        // A dispenser sets a box down: away from itself over air, upwards on a block.
        const auto dispense = [&](int x, int z, bool floor) {
            s.blocks.Write({0, x + 1, 79, z}, floor ? block("stone") : BlockRegistry::kAir);
            s.blocks.Write({0, x + 1, 80, z}, 0);
            s.blocks.Write({0, x, 80, z},
                           state("dispenser", {{"facing_direction", int32_t(5)}, {"triggered_bit", false}}));
            s.containers.At({0, x, 80, z})->slots[0] = drop;
            s.blocks.Write({0, x, 81, z}, block("redstone_block"));
            a.Settle(10);
            const BlockContainer* placed = s.containers.Find({0, x + 1, 80, z});
            CHECK(s.dimensions.BlockAt({0, x + 1, 80, z}) == block("purple_shulker_box"));
            CHECK(placed && placed->facing == (floor ? 1 : 5) && placed->slots[4].Same(tagged));
            CHECK(s.containers.At({0, x, 80, z})->slots[0].Empty());
        };
        dispense(2, 10, true);
        dispense(2, 13, false);
        // The opening lid moves what is in its way until it stands half a block out.
        s.blocks.Write({0, 6, 80, 10}, block("purple_shulker_box"));
        s.containers.Unpack({0, 6, 80, 10}, drop, 5);
        s.blocks.Write({0, 7, 79, 10}, block("stone"));
        const auto cow = s.actors.In(kOverworld).Spawn().mob("minecraft:cow", 7.6, 80, 10.5);
        CHECK(cow);
        if (!cow)
            return 1;
        cow.emplace<actor::NoAi>();
        s.items.Spawn(tagged, {kOverworld, 7.2, 80, 10.5}, 1000);
        s.items.Spawn(tagged, {kOverworld, 7.2, 80, 12.5}, 1000);
        const auto cowX = [&] {
            return cow.get<actor::Position>().x;
        };
        const auto xOf = [&](size_t fromLast) {
            const auto lying = s.actors.In(kOverworld).Items();
            return lying[lying.size() - fromLast].get<actor::Position>().x;
        };
        a.Settle(2);
        const double inWay = xOf(2), aside = xOf(1);
        if (!open(s, *p, 6, 80, 10, 27))
            return 1;
        a.Settle(14);
        constexpr double kHalfCow = 0.45, kLidEnd = 7.5;
        CHECK(std::abs(cowX() - kHalfCow - kLidEnd) < 0.06);
        CHECK(xOf(2) - inWay > 0.3 && xOf(2) - inWay < 0.51);
        CHECK(std::abs(xOf(1) - aside) < 0.01);
        s.windows.Close(*p);
        // An explosion never eats a box.
        const auto boxesLying = [&] {
            return std::ranges::count_if(droppedItems(s), [&](const actor::DroppedItem& item) {
                return item.stack.Same(drop);
            });
        };
        place(13, 13);
        const auto lying = boxesLying();
        CHECK(s.actors.In(kOverworld).Spawn().tnt(12.5, 80, 13.5, 1));
        a.Settle(4);
        CHECK(s.dimensions.BlockAt({0, 13, 80, 13}) == BlockRegistry::kAir);
        CHECK(boxesLying() == lying + 1);
        // Creative: picking gives the colour, breaking leaves only a box that holds something.
        p->SetGameMode(1);
        for (const char* name : {"undyed_shulker_box", "lime_shulker_box"}) {
            s.blocks.Write({0, 4, 80, 8}, block(name));
            proto::BlockPickRequestPacket pick;
            pick.x = 4;
            pick.y = 80;
            pick.z = 8;
            a.Send(pick);
            a.Settle(3);
            CHECK(p->Inventory().Held().networkId ==
                  catalog.ItemByName(std::string("minecraft:") + name)->networkId);
            had = droppedItems(s).size();
            CHECK(s.breaking.Break(*p, {kOverworld, 4, 80, 8}));
            CHECK(droppedItems(s).size() == had);
        }
        place(4, 8);
        had = droppedItems(s).size();
        CHECK(s.breaking.Break(*p, {kOverworld, 4, 80, 8}));
        CHECK(lastDrop(had).Same(drop));
        p->SetGameMode(0);
        // Two Ender Chests share the same player's inventory, never another player's inventory.
        s.blocks.Write({0, 8, 80, 5}, block("ender_chest"));
        s.blocks.Write({0, 8, 80, 7}, block("ender_chest"));
        if (!open(s, *p, 8, 80, 5, 27) || !open(s, *q, 8, 80, 5, 27))
            return 1;
        setSlot(s, *p, 3, tagged);
        CHECK(q->Inventory().container[3].Empty());
        s.windows.Close(*p);
        if (!open(s, *p, 8, 80, 7, 27))
            return 1;
        CHECK(p->Inventory().container[3].Same(tagged));
        auto other = q->Inventory().MakeStack(coalId, 7);
        setSlot(s, *q, 3, other);
        // Removing the physical block closes only viewers of that block; contents remain personal.
        s.blocks.Write({0, 8, 80, 5}, 0);
        CHECK(q->Inventory().containerKind == -1);
        CHECK(q->Inventory().enderChest[3].Same(other));
        CHECK(p->Inventory().container[3].Same(tagged));
        s.windows.Close(*p);
        // Double chest across chunk border. Use the BDS observed north-facing lead (west half).
        p->Teleport(15.5, 81.62, 7.5);
        q->Teleport(16.5, 81.62, 7.5);
        const auto chest = state("chest", {{"minecraft:cardinal_direction", std::string("north")}});
        s.blocks.Write({0, 15, 80, 5}, chest);
        s.blocks.Write({0, 16, 80, 5}, chest);
        if (!open(s, *p, 16, 80, 5, 54) || !open(s, *q, 15, 80, 5, 54))
            return 1;
        setSlot(s, *p, 4, tagged);
        CHECK(q->Inventory().container[4].Same(tagged));
        setSlot(s, *q, 32, other);
        CHECK(p->Inventory().container[32].Same(other));
        // A third adjacent chest must not merge into an existing pair.
        s.blocks.Write({0, 17, 80, 5}, chest);
        s.windows.Close(*q);
        if (!open(s, *q, 17, 80, 5, 27))
            return 1;
        s.windows.Close(*q);
        s.windows.Close(*p);
        if (!open(s, *p, 15, 80, 5, 54))
            return 1;
        CHECK(p->Inventory().container[32].Same(other));
        // Fill first half; automation must transfer to the remaining slots of the other half.
        for (int i = 0; i < 27; i++)
            setSlot(s, *p, i, p->Inventory().MakeStack(coalId, 64));
        s.windows.Close(*p);
        const auto dropper = state("dropper", {{"facing_direction", int32_t(5)}, {"triggered_bit", false}});
        s.blocks.Write({0, 14, 80, 5}, dropper);
        if (!open(s, *p, 14, 80, 5, 9))
            return 1;
        setSlot(s, *p, 0, tagged);
        s.windows.Close(*p);
        s.blocks.Write({0, 14, 79, 5}, block("redstone_block"));
        a.Settle(12);
        if (!open(s, *p, 16, 80, 5, 54))
            return 1;
        CHECK(count(p->Inventory().container, diamond) == 1);
        CHECK(p->Inventory().container[32].Same(other));
        s.windows.Close(*p);
        // Trapped chest power follows viewer count, not the 54-slot contents.
        const auto trapped = state("trapped_chest", {{"minecraft:cardinal_direction", std::string("north")}});
        s.blocks.Write({0, 15, 80, 10}, trapped);
        s.blocks.Write({0, 16, 80, 10}, trapped);
        for (int x : {14, 17}) {
            s.blocks.Write({0, x, 79, 10}, block("stone"));
            s.blocks.Write({0, x, 80, 10}, block("redstone_wire"));
        }
        const auto power = [&](int x) {
            for (const auto& [k, v] : BlockRegistry::Instance().States(s.dimensions.BlockAt({0, x, 80, 10})))
                if (k == "redstone_signal")
                    if (const auto* n = std::get_if<int32_t>(&v))
                        return *n;
            return -1;
        };
        p->Teleport(15.5, 81.62, 9.0);
        q->Teleport(16.5, 81.62, 9.0);
        a.Settle(6);
        CHECK(power(14) == 0 && power(17) == 0);
        if (!open(s, *p, 15, 80, 10, 54))
            return 1;
        a.Settle(6);
        CHECK(power(14) == 1 && power(17) == 1);
        setSlot(s, *p, 0, tagged);
        a.Settle(4);
        CHECK(power(14) == 1 && power(17) == 1);
        if (!open(s, *q, 16, 80, 10, 54))
            return 1;
        a.Settle(6);
        CHECK(power(14) == 2 && power(17) == 2);
        s.windows.Close(*p);
        a.Settle(6);
        CHECK(power(14) == 1 && power(17) == 1);
        s.windows.Close(*q);
        a.Settle(6);
        CHECK(power(14) == 0 && power(17) == 0);
        if (!open(s, *p, 15, 80, 10, 54))
            return 1;
        a.Settle(4);
        CHECK(power(14) == 1);
        s.blocks.Write({0, 15, 80, 10}, 0);
        a.Settle(6);
        CHECK(power(14) == 0 && power(17) == 0);
        s.saver.Save();
        a.endpoint->Close();
        b.endpoint->Close();
        a.Settle(3);
        s.Stop();
    }
    {
        Server s(config(dir));
        std::string error;
        CHECK(s.Start(error));
        Client a(s, "PortableA"), b(s, "PortableB");
        auto* p = join(a);
        auto* q = join(b);
        if (!p || !q)
            return 1;
        s.dimensions.World(kOverworld).Load({0, 0});
        s.dimensions.World(kOverworld).Load({1, 0});
        a.Settle(4);
        p->Teleport(7.5, 81.62, 7.5);
        q->Teleport(7.5, 81.62, 8.5);
        if (!open(s, *p, 6, 80, 5, 27))
            return 1;
        CHECK(p->Inventory().container[4].name == "portable diamond");
        CHECK(p->Inventory().container[4].count == 5);
        s.windows.Close(*p);
        if (!open(s, *p, 8, 80, 7, 27) || !open(s, *q, 8, 80, 7, 27))
            return 1;
        CHECK(p->Inventory().container[3].networkId == diamond && p->Inventory().container[3].count == 5);
        CHECK(q->Inventory().container[3].networkId == coalId && q->Inventory().container[3].count == 7);
        s.windows.Close(*p);
        s.windows.Close(*q);
        p->Teleport(15.5, 81.62, 7.5);
        q->Teleport(16.5, 81.62, 7.5);
        if (!open(s, *p, 16, 80, 5, 54) || !open(s, *q, 15, 80, 5, 54))
            return 1;
        CHECK(count(p->Inventory().container, diamond) == 1);
        CHECK(p->Inventory().container[32].count == 7);
        const auto before = droppedItems(s).size();
        s.blocks.Write({0, 15, 80, 5}, 0);
        CHECK(p->Inventory().containerKind == -1 && q->Inventory().containerKind == -1);
        CHECK(droppedItems(s).size() == before + 27);
        if (!open(s, *p, 16, 80, 5, 27))
            return 1;
        CHECK(count(p->Inventory().container, diamond) == 1);
        CHECK(p->Inventory().container[5].count == 7);
        s.windows.Close(*p);
        a.endpoint->Close();
        b.endpoint->Close();
        a.Settle(3);
        s.Stop();
    }
    fs::remove_all(dir);
    if (g_failed)
        return 1;
    std::printf("server_portable_storage_test: ok\n");
    return 0;
}
