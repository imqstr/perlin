#include "test_util.hpp"
#include <cstdlib>
#include "support/LoopbackClient.hpp"
#include "server/Server.hpp"
#include "network/session/Session.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/loot/BedrockLoot.hpp"
#include "world/inventory/Durability.hpp"
#include "support/Actors.hpp"
#include "world/actor/component/Components.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

using namespace perlin::server;
using namespace perlin::server::testactors;
using namespace perlin::server::testclient;
namespace fs = std::filesystem;
namespace {
    uint16_t block(const char* n) {
        return BlockCatalog::Instance().DefaultBlock(std::string("minecraft:") + n);
    }
    int16_t item(const char* n) {
        const auto* i = BlockCatalog::Instance().ItemByName(std::string("minecraft:") + n);
        CHECK(i);
        return i ? i->networkId : 0;
    }
    void rod(Session& s) {
        s.Inventory().selected = 0;
        s.Inventory().main[0] = s.Inventory().MakeStack(item("fishing_rod"), 1);
    }
    void use(Client& c) {
        proto::InventoryTransactionPacket packet;
        packet.transaction.transactionType = proto::TransactionTransactionType::ItemUse;
        auto& u = packet.transaction.transactionData.emplace<1>();
        u.actionType = proto::TransactionUseItemActionType::ClickAir;
        u.hotbarSlot = 0;
        c.Send(packet);
    }
    entt::handle hook(Server& s, Session& p) {
        entt::handle out;
        for (const auto& m : s.actors.In(p.DimensionId()).All())
            if (m.all_of<actor::FishingHook>() && m.get<actor::Shooter>().id == p.Id()) {
                CHECK(!out);
                out = m;
            }
        return out;
    }
    void write(const fs::path& root, const char* key, const char* contents) {
        const auto p = root / "loot_tables" / (std::string(key) + ".json");
        fs::create_directories(p.parent_path());
        std::ofstream(p) << contents;
    }
    bool event(Client& c, uint64_t id, proto::EntityEventPacketEventId e) {
        for (const auto& p : c.Take<proto::EntityEventPacket>())
            if (p.runtimeEntityId == id && p.eventId == e)
                return true;
        return false;
    }
}
int main(int argc, char** argv) {
    const auto dir =
        fs::temp_directory_path() /
        ("perlite_fishing_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path p;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(p, ec);
        }
    } cleanup{dir};
    ServerConfig cfg;
    cfg.gameMode = 0;
    cfg.generator = "flat";
    cfg.loopbackOnly = true;
    cfg.worldStorage = "none";
    cfg.viewDistance = 2;
    cfg.maxThreads = 2;
    cfg.dataDir = (dir / "world").string();
    Server s(cfg);
    std::string error;
    if (!s.Start(error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    s.rules.Set("domobspawning", 0);
    // Verify that the actual BDS fishing graph (including treasure) rolls, and
    // randomized enchantment output is constrained to legal rod/bow/book types.
    if (argc > 1 && std::string(argv[1]) == "--pack") {
        const char* fixture = std::getenv("PERLITE_VANILLA_PACK");
        if (!fixture || !*fixture) {
            std::fprintf(stderr, "Set PERLITE_VANILLA_PACK to an offline reference fixture\n");
            return 1;
        }
        bedrockloot::Load(fixture);
        for (auto key : {"gameplay/fishing", "gameplay/jungle_fishing", "gameplay/fishing/treasure"})
            CHECK(bedrockloot::Supported(key));
        std::mt19937 rng(42);
        int enchanted = 0;
        bedrockloot::Context ctx;
        for (int i = 0; i < 512; ++i) {
            ctx.luck = i % 4;
            auto result = bedrockloot::Roll("gameplay/fishing/treasure", ctx, rng);
            CHECK(result && result->size() == 1);
            if (!result || result->empty())
                continue;
            const auto& it = result->front();
            if (it.networkId == item("bow") || it.networkId == item("fishing_rod") ||
                it.networkId == item("enchanted_book")) {
                CHECK(!it.enchants.empty());
                ++enchanted;
                for (const auto& [id, l] : it.enchants) {
                    CHECK(l > 0);
                    if (it.networkId == item("fishing_rod"))
                        CHECK(id == 17 || id == 23 || id == 24 || id == 26 || id == 28);
                    if (it.networkId == item("bow"))
                        CHECK(id == 17 || (id >= 19 && id <= 22) || id == 26 || id == 28);
                }
                CHECK(!(it.Enchant(22) && it.Enchant(26)));
            }
        }
        CHECK(enchanted > 100);
        for (auto key : {"gameplay/fishing", "gameplay/jungle_fishing"})
            for (int i = 0; i < 512; ++i) {
                ctx.luck = i % 4;
                auto result = bedrockloot::Roll(key, ctx, rng);
                CHECK(result && !result->empty());
            }
    }
    // Override the in-memory pack only for a deterministic live catch test.
    const auto root = dir / "pack";
    write(root, "gameplay/fishing",
          R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:cod"}]}]})");
    write(root, "gameplay/jungle_fishing",
          R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:salmon"}]}]})");
    auto coverage = bedrockloot::Load(root.string());
    CHECK(coverage.supported == 2);
    Client a(s, "FishingTest");
    Join(a, 2);
    a.Send(proto::SetLocalPlayerAsInitializedPacket{});
    a.Settle(6);
    auto* p = s.players.FindByName(a.name);
    CHECK(p && p->InGame());
    if (!p)
        return 1;
    s.dimensions.World(kOverworld).Load({0, 0});
    for (int x = 2; x <= 10; ++x)
        for (int z = 3; z <= 13; ++z) {
            s.blocks.Write({0, x, 79, z}, block("stone"));
            s.blocks.Write({0, x, 80, z},
                           (x == 2 || x == 10 || z == 3 || z == 13) ? block("stone") : block("water"));
        }
    s.blocks.Write({0, 6, 80, 3}, block("stone"));
    p->Teleport(6.5, 82.62, 3.5, 0, 40);
    a.Settle(4);
    rod(*p);
    a.Take<proto::AddEntityPacket>();
    use(a);
    use(a);
    a.Settle(3);
    auto h = hook(s, *p);
    CHECK(h);
    if (!h)
        return 1;
    const auto id = idOf(h);
    CHECK(p->Inventory().Held().damage == 0);
    bool shown = false;
    for (const auto& add : a.Take<proto::AddEntityPacket>())
        if (add.runtimeId == id) {
            CHECK(add.entityType == "minecraft:fishing_hook");
            for (const auto& m : add.metadata)
                if (m.key == proto::MetadataDictionaryEntryKey::OwnerEid)
                    shown = true;
        }
    CHECK(shown);
    const auto floats = [&] {
        return h && h.all_of<actor::InWater>();
    };
    for (int i = 0; i < 20 && h && !floats(); ++i) {
        s.Tick();
        h = hook(s, *p);
    }
    CHECK(floats());
    if (!floats())
        return 1;
    auto& line = h.get<actor::FishingHook>();
    CHECK(line.waitTicks > 0 && line.waitTicks <= 600);
    line.waitTicks = 2;
    a.Settle(4);
    CHECK(line.biteTicks > 0);
    CHECK(event(a, id, proto::EntityEventPacketEventId::FishHookHook));
    a.Take<proto::AddItemEntityPacket>();
    use(a);
    a.Settle(4);
    CHECK(!hook(s, *p));
    CHECK(p->Inventory().Held().damage == 1);
    bool caught = false;
    for (const auto& add : a.Take<proto::AddItemEntityPacket>())
        if (add.item.networkId == item("cod") && add.isFromFishing)
            caught = true;
    CHECK(caught);
    // A missed bite does not consume the rod or award loot.
    use(a);
    a.Settle(4);
    h = hook(s, *p);
    CHECK(h);
    if (h) {
        h.emplace_or_replace<actor::InWater>();
        h.remove<actor::Stuck>();
        h.get<actor::FishingHook>() = {.waitTicks = 200};
        use(a);
        a.Settle(2);
        CHECK(!hook(s, *p) && p->Inventory().Held().damage == 1);
    }
    // Cancel immediately when the owner changes away from the rod.
    use(a);
    a.Settle(2);
    CHECK(hook(s, *p));
    p->Inventory().selected = 1;
    a.Settle(2);
    CHECK(!hook(s, *p));
    // A dry solid hit sticks; reeling a stuck hook damages the rod twice.
    rod(*p);
    p->Teleport(6.5, 82.62, 3.5, 180, 90);
    use(a);
    a.Settle(4);
    h = hook(s, *p);
    CHECK(h && h.all_of<actor::Stuck>());
    if (h) {
        use(a);
        a.Settle(2);
        CHECK(!hook(s, *p));
        CHECK(p->Inventory().Held().damage == 2);
    }
    // A cast cannot keep a remote or unloaded world column alive.
    rod(*p);
    p->Teleport(6.5, 82.62, 3.5, 0, 40);
    use(a);
    a.Settle(2);
    CHECK(hook(s, *p));
    p->Teleport(80.5, 82.62, 3.5);
    a.Settle(2);
    CHECK(!hook(s, *p));
    // Unbreaking uses independent wear trials and the armor-specific chance.
    std::mt19937 wear(71);
    ItemStack u = p->Inventory().MakeStack(item("fishing_rod"), 1);
    u.enchants = {{17, 3}};
    const int toolLoss = durability::Loss(u, 10000, false, wear),
              armorLoss = durability::Loss(u, 10000, true, wear);
    CHECK(toolLoss > 2300 && toolLoss < 2700 && armorLoss > 6700 && armorLoss < 7300);
    // Real XP orb pickup must repair an equipped Mending rod, not a damaged
    // Mending item in an unrelated inventory slot. Command XP bypasses repair.
    p->Teleport(6.5, 82.62, 3.5);
    rod(*p);
    p->Inventory().main[0].damage = 20;
    p->Inventory().main[0].enchants = {{26, 1}};
    p->Inventory().main[10] = p->Inventory().MakeStack(item("diamond_pickaxe"), 1);
    p->Inventory().main[10].damage = 50;
    p->Inventory().main[10].enchants = {{26, 1}};
    p->AddExperience(1);
    CHECK(p->Inventory().main[0].damage == 20);
    s.actors.In(kOverworld).Spawn().experience(p->X(), p->Y() - 1.0, p->Z(), 7);
    for (int t = 0; t < 100 && p->Inventory().main[0].damage > 6; ++t)
        s.Tick();
    CHECK(p->Inventory().main[0].damage <= 6 && p->Inventory().main[10].damage == 50);
    // Binding prevents all inventory take/swap/drop routes out of equipped
    // armor in survival, but creative mode may remove the item.
    PlayerInventory bound;
    bound.armor[0] = bound.MakeStack(item("diamond_helmet"), 1);
    bound.armor[0].enchants = {{27, 1}};
    proto::ItemStackRequest req;
    proto::ItemStackRequestActionsEntry move;
    move.typeId = proto::ItemStackRequestActionsEntryTypeId::Take;
    move.count = 1;
    move.source.slotType.containerId = proto::ContainerSlotType::Armor;
    move.source.slot = 0;
    move.destination.slotType.containerId = proto::ContainerSlotType::HotbarAndInventory;
    move.destination.slot = 0;
    req.actions.push_back(move);
    CHECK(!ApplyStackRequest(bound, req, false).ok && !bound.armor[0].Empty());
    CHECK(ApplyStackRequest(bound, req, true).ok && bound.armor[0].Empty());
    // Vanishing items disappear on death while other items are dropped.
    p->Inventory().main[0] = p->Inventory().MakeStack(item("diamond_sword"), 1);
    p->Inventory().main[0].enchants = {{28, 1}};
    p->Inventory().main[1] = p->Inventory().MakeStack(item("golden_sword"), 1);
    s.rules.Set("keepinventory", 0);
    p->Kill();
    bool vanished = true, normalDropped = false;
    for (const auto& d : droppedItems(s)) {
        if (d.stack.networkId == item("diamond_sword"))
            vanished = false;
        if (d.stack.networkId == item("golden_sword"))
            normalDropped = true;
    }
    CHECK(vanished && normalDropped);
    s.Stop();
    std::printf(
        "Fishing cast, hook events, native loot dispatch, equipment enchantments, rod/owner cleanup: %d failures\n",
        g_failed);
    return g_failed ? 1 : 0;
}
