#include "test_util.hpp"
#include "support/LoopbackClient.hpp"
#include "network/session/Session.hpp"
#include "world/container/ContainerKind.hpp"
#include "world/crafting/Crafter.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "support/Actors.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>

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
        c.levelName = "Crafter";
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
    Session* join(Client& c) {
        Join(c, 2);
        c.Send(proto::SetLocalPlayerAsInitializedPacket{});
        c.Settle(6);
        auto* s = c.server.players.FindByName(c.name);
        CHECK(s && s->InGame());
        return s;
    }
    bool open(Server& s, Session& p, int x, int y, int z, size_t slots) {
        bool ok = s.blockUse.Use(p, {kOverworld, x, y, z});
        CHECK(ok);
        CHECK(p.Inventory().container.size() == slots);
        return ok && p.Inventory().container.size() == slots;
    }
    void setSlot(Server& s, Session& p, int slot, ItemStack item) {
        p.Inventory().container[slot] = std::move(item);
        s.windows.Sync(p);
    }
    int count(const std::vector<ItemStack>& items, int id) {
        int n = 0;
        for (const auto& i : items)
            if (i.networkId == id)
                n += i.count;
        return n;
    }
    bool bit(Server& s, int x, int y, int z, std::string_view key) {
        for (const auto& [k, v] : BlockRegistry::Instance().States(s.dimensions.BlockAt({0, x, y, z})))
            if (k == key)
                if (const auto* b = std::get_if<bool>(&v))
                    return *b;
        CHECK(false);
        return false;
    }
    void toggle(Client& c, int x, int y, int z, int slot, bool disabled) {
        proto::ToggleCrafterSlotRequestPacket r;
        r.position = {x, y, z};
        r.slot = static_cast<uint8_t>(slot);
        r.disabled = disabled;
        c.Send(r);
        c.Settle(2);
    }
    bool move(Client& c, Session& p, int from, int to, int n,
              proto::ContainerSlotType type = proto::ContainerSlotType::Crafter) {
        proto::ItemStackRequestPacket packet;
        proto::ItemStackRequest req;
        req.requestId = 1234;
        proto::ItemStackRequestActionsEntry a;
        a.typeId = proto::ItemStackRequestActionsEntryTypeId::Place;
        a.count = static_cast<uint8_t>(n);
        a.source.slotType.containerId = proto::ContainerSlotType::HotbarAndInventory;
        a.source.slot = from;
        a.source.stackId = p.Inventory().main[from].stackId;
        a.destination.slotType.containerId = type;
        a.destination.slot = to;
        a.destination.stackId = p.Inventory().container[to].stackId;
        req.actions.push_back(a);
        packet.requests.push_back(req);
        c.Take<proto::ItemStackResponsePacket>();
        c.Send(packet);
        c.Settle(2);
        for (const auto& r : c.Take<proto::ItemStackResponsePacket>())
            for (const auto& e : r.responses)
                if (e.requestId == 1234)
                    return e.status == proto::ItemStackResponsesEntryStatus::Ok;
        CHECK(false);
        return false;
    }
}
int main() {
    auto dir =
        fs::temp_directory_path() /
        ("perlite_crafter_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    int16_t logId = 0, plankId = 0, stickId = 0;
    {
        Server s(config(dir));
        std::string error;
        if (!s.Start(error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        Client a(s, "CrafterA"), b(s, "CrafterB");
        auto* p = join(a);
        auto* q = join(b);
        if (!p || !q)
            return 1;
        s.dimensions.World(kOverworld).Load({0, 0});
        s.dimensions.World(kOverworld).Load({1, 0});
        a.Settle(3);
        auto& cat = BlockCatalog::Instance();
        const auto* log = cat.ItemByName("minecraft:oak_log");
        const auto* plank = cat.ItemByName("minecraft:oak_planks");
        const auto* stick = cat.ItemByName("minecraft:stick");
        CHECK(log && plank && stick);
        if (!log || !plank || !stick)
            return 1;
        logId = log->networkId;
        plankId = plank->networkId;
        stickId = stick->networkId;
        const auto crafter =
            state("crafter",
                  {{"crafting", false}, {"orientation", std::string("east_up")}, {"triggered_bit", false}});
        auto set = [&](int x, int y, int z, uint16_t id) {
            s.blocks.Write({0, x, y, z}, id);
        };
        p->Teleport(15.5, 81.62, 7.5);
        q->Teleport(16.5, 81.62, 7.5);
        set(15, 80, 5, crafter);
        set(16, 80, 5, block("chest"));
        if (!open(s, *p, 15, 80, 5, 9) || !open(s, *q, 15, 80, 5, 9))
            return 1;
        a.Settle(2);
        const auto windows = a.Take<proto::ContainerOpenPacket>();
        CHECK(std::ranges::any_of(windows, [](const auto& w) {
            return w.windowType == proto::WindowType::Crafter;
        }));
        toggle(a, 15, 80, 5, 8, true);
        CHECK(p->Inventory().crafterDisabled == 256 && q->Inventory().crafterDisabled == 256);
        const auto actors = a.Take<proto::BlockEntityDataPacket>();
        CHECK(std::ranges::any_of(actors, [](const auto& w) {
            nbt::Value n;
            return nbt::Read(w.nbt.bytes, nbt::Encoding::Network, n) && n.String("id") == "Crafter" &&
                   n.Int("disabled_slots") == 256;
        }));
        p->Inventory().main[0] = p->Inventory().MakeStack(logId, 2);
        CHECK(!move(a, *p, 0, 8, 1));
        CHECK(!move(a, *p, 0, 0, 1, proto::ContainerSlotType::Container));
        CHECK(p->Inventory().main[0].count == 2);
        CHECK(move(a, *p, 0, 0, 2));
        CHECK(q->Inventory().container[0].count == 2);
        toggle(a, 15, 80, 5, 0, true);
        CHECK(p->Inventory().crafterDisabled == 256); // cannot disable an occupied cell
        toggle(a, 16, 80, 5, 7, true);
        CHECK(p->Inventory().crafterDisabled == 256); // invalid position
        s.windows.Close(*q);
        if (!open(s, *q, 16, 80, 5, 27))
            return 1;
        set(15, 79, 5, block("redstone_block"));
        a.Settle(8);
        CHECK(bit(s, 15, 80, 5, "triggered_bit"));
        CHECK(bit(s, 15, 80, 5, "crafting"));
        CHECK(p->Inventory().container[0].count == 1);
        CHECK(count(q->Inventory().container, plankId) == 4);
        a.Settle(20);
        CHECK(!bit(s, 15, 80, 5, "crafting"));
        CHECK(count(q->Inventory().container, plankId) == 4);
        set(15, 79, 5, 0);
        a.Settle(4);
        set(15, 79, 5, block("redstone_block"));
        a.Settle(20);
        CHECK(p->Inventory().container[0].Empty());
        CHECK(count(q->Inventory().container, plankId) == 8);
        // A shifted shaped recipe; one pulse consumes one ingredient per slot.
        set(15, 79, 5, 0);
        a.Settle(4);
        setSlot(s, *p, 1, p->Inventory().MakeStack(plankId, 2));
        setSlot(s, *p, 4, p->Inventory().MakeStack(plankId, 2));
        set(15, 79, 5, block("redstone_block"));
        a.Settle(8);
        CHECK(count(q->Inventory().container, stickId) == 4);
        CHECK(p->Inventory().container[1].count == 1 && p->Inventory().container[4].count == 1);
        // An unrelated occupied slot prevents a recipe and protects all inputs.
        set(15, 79, 5, 0);
        a.Settle(4);
        setSlot(s, *p, 7, p->Inventory().MakeStack(logId, 1));
        set(15, 79, 5, block("redstone_block"));
        a.Settle(8);
        CHECK(count(q->Inventory().container, stickId) == 4);
        CHECK(p->Inventory().container[7].count == 1);
        CHECK(p->Inventory().container[1].count == 1);
        setSlot(s, *p, 7, {});
        set(15, 79, 5, 0);
        a.Settle(4);
        // A full receiving container does not delete results. It ejects them.
        for (int i = 0; i < 27; ++i)
            setSlot(s, *q, i, q->Inventory().MakeStack(logId, 64));
        const auto before = droppedItems(s).size();
        set(15, 79, 5, block("redstone_block"));
        a.Settle(8);
        CHECK(p->Inventory().container[1].Empty());
        CHECK(p->Inventory().container[4].Empty());
        CHECK(droppedItems(s).size() > before);
        CHECK(std::ranges::any_of(droppedItems(s), [&](const auto& e) {
            return e.stack.networkId == stickId && e.stack.count == 4;
        }));
        s.windows.Close(*p);
        s.windows.Close(*q);
        // Automation fills empty enabled slots rather than stacking the first one.
        p->Teleport(9.5, 81.62, 7.5);
        set(9, 80, 5, crafter);
        set(9, 81, 5, state("hopper", {{"facing_direction", int32_t(0)}, {"toggle_bit", false}}));
        if (!open(s, *p, 9, 80, 5, 9))
            return 1;
        toggle(a, 9, 80, 5, 1, true);
        toggle(a, 9, 80, 5, 2, true);
        s.windows.Close(*p);
        if (!open(s, *p, 9, 81, 5, 5))
            return 1;
        setSlot(s, *p, 0, p->Inventory().MakeStack(plankId, 4));
        s.windows.Close(*p);
        a.Settle(38);
        if (!open(s, *p, 9, 80, 5, 9))
            return 1;
        CHECK(p->Inventory().container[0].count == 1 && p->Inventory().container[3].count == 1 &&
              p->Inventory().container[4].count == 1 && p->Inventory().container[5].count == 1);
        CHECK(p->Inventory().container[1].Empty() && p->Inventory().container[2].Empty());
        CHECK(p->Inventory().crafterDisabled == 6);
        s.windows.Close(*p);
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
        Client a(s, "CrafterA");
        auto* p = join(a);
        if (!p)
            return 1;
        s.dimensions.World(kOverworld).Load({0, 0});
        s.dimensions.World(kOverworld).Load({1, 0});
        a.Settle(4);
        p->Teleport(9.5, 81.62, 7.5);
        if (!open(s, *p, 9, 80, 5, 9))
            return 1;
        CHECK(p->Inventory().crafterDisabled == 6);
        CHECK(count(p->Inventory().container, plankId) == 4);
        s.windows.Close(*p);
        p->Teleport(15.5, 81.62, 7.5);
        if (!open(s, *p, 15, 80, 5, 9))
            return 1;
        CHECK(p->Inventory().crafterDisabled == 256);
        CHECK(count(p->Inventory().container, plankId) == 0);
        s.windows.Close(*p);
        a.endpoint->Close();
        a.Settle(3);
        s.Stop();
    }
    fs::remove_all(dir);
    if (g_failed)
        return 1;
    std::printf("server_crafter_test: ok\n");
    return 0;
}
