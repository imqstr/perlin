#include "test_util.hpp"
#include "support/LoopbackClient.hpp"
#include "server/Server.hpp"
#include "network/session/Session.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/storage/LevelDb.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cmath>

using namespace perlin::server;
using namespace perlin::server::testclient;
namespace fs = std::filesystem;
namespace {
    ServerConfig config(const fs::path& path) {
        ServerConfig c;
        c.gameMode = 0;
        c.generator = "flat";
        c.loopbackOnly = true;
        c.worldStorage = "leveldb";
        c.viewDistance = 2;
        c.dataDir = path.string();
        c.levelName = "Animals";
        c.seed = 42;
        c.randomSeed = false;
        return c;
    }
    Session* join(Client& client) {
        Join(client, 2);
        client.Send(proto::SetLocalPlayerAsInitializedPacket{});
        client.Settle(6);
        auto* p = client.server.players.FindByName(client.name);
        CHECK(p && p->InGame());
        return p;
    }
    uint16_t block(const char* n) {
        return BlockCatalog::Instance().DefaultBlock(std::string("minecraft:") + n);
    }
    int16_t item(const char* n) {
        const auto* c = BlockCatalog::Instance().ItemByName(std::string("minecraft:") + n);
        CHECK(c);
        return c ? c->networkId : 0;
    }
    void hold(Session& p, const char* name, int count = 1) {
        p.Inventory().selected = 0;
        p.Inventory().main[0] = name ? p.Inventory().MakeStack(item(name), count) : ItemStack{};
    }
    void interact(Client& client, uint64_t id) {
        proto::InventoryTransactionPacket hit;
        hit.transaction.transactionType = proto::TransactionTransactionType::ItemUseOnEntity;
        auto& on = hit.transaction.transactionData.emplace<2>();
        on.entityRuntimeId = id;
        on.actionType = proto::TransactionTransactionDataCase1ActionType::Interact;
        on.hotbarSlot = 0;
        client.Send(hit);
        client.Settle(2);
    }
    Mob* spawn(Server& s, const char* name, double x, double z, bool persistent = true) {
        auto* m = s.actors.In(kOverworld).Spawn(std::string("minecraft:") + name, x, 80, z, persistent);
        CHECK(m);
        return m;
    }
    int drops(const Server& s, const char* n) {
        int count = 0;
        const auto id = item(n);
        for (const auto& d : s.items.All())
            if (d.stack.networkId == id)
                count += d.stack.count;
        return count;
    }
    bool metadata(const std::vector<proto::SetEntityDataPacket>& list, uint64_t id,
                  proto::MetadataDictionaryEntryKey key) {
        for (const auto& p : list)
            if (p.runtimeEntityId == id)
                for (const auto& m : p.metadata)
                    if (m.key == key)
                        return true;
        return false;
    }
}
int main() {
    const auto dir =
        fs::temp_directory_path() /
        ("perlite_animals_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    uint64_t cowId = 0, sheepId = 0, childId = 0, wolfId = 0, catId = 0, removed = 0, temporary = 0,
             netherId = 0;
    std::string owner;
    float petHealth = 0;
    {
        Server s(config(dir));
        std::string error;
        if (!s.Start(error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        s.rules.Set("domobspawning", 0);
        Client a(s, "AnimalA"), b(s, "AnimalB");
        auto* p = join(a);
        auto* q = join(b);
        if (!p || !q)
            return 1;
        owner = p->StorageId();
        s.dimensions.World(kOverworld).Load({0, 0});
        for (int x = 1; x <= 14; ++x)
            for (int z = 1; z <= 14; ++z)
                s.blocks.Write({0, x, 79, z}, block("grass_block"));
        p->Teleport(6.5, 81.62, 6.5);
        q->Teleport(7.5, 81.62, 6.5);
        a.Settle(4);
        auto* cow = spawn(s, "cow", 5.5, 5.5);
        auto* cow2 = spawn(s, "cow", 5.5, 7.5);
        auto* sheep = spawn(s, "sheep", 8.5, 5.5);
        auto* chicken = spawn(s, "chicken", 9.5, 7.5);
        auto* wolf = spawn(s, "wolf", 8.5, 8.5);
        auto* cat = spawn(s, "cat", 4.5, 8.5);
        if (!cow || !cow2 || !sheep || !chicken || !wolf || !cat)
            return 1;
        cowId = cow->id;
        sheepId = sheep->id;
        wolfId = wolf->id;
        catId = cat->id;
        hold(*p, "bucket");
        interact(a, cowId);
        CHECK(p->Inventory().Held().networkId == item("milk_bucket"));
        hold(*p, "bucket", 3);
        interact(a, cowId);
        CHECK(p->Inventory().Held().count == 2);
        int milk = 0;
        for (const auto& i : p->Inventory().main)
            if (i.networkId == item("milk_bucket"))
                milk += i.count;
        CHECK(milk >= 1);
        hold(*p, "red_dye", 2);
        interact(a, sheepId);
        CHECK(sheep->color == 14 && p->Inventory().Held().count == 1);
        a.Take<proto::SetEntityDataPacket>();
        hold(*p, "shears");
        const int wool = drops(s, "red_wool");
        interact(a, sheepId);
        CHECK(sheep->sheared);
        CHECK(p->Inventory().Held().damage == 1);
        CHECK(drops(s, "red_wool") - wool >= 1 && drops(s, "red_wool") - wool <= 3);
        CHECK(metadata(a.Take<proto::SetEntityDataPacket>(), sheepId,
                       proto::MetadataDictionaryEntryKey::Flags));
        const int after = drops(s, "red_wool");
        interact(a, sheepId);
        CHECK(p->Inventory().Held().damage == 1 && drops(s, "red_wool") == after);
        sheep->x = 8.5;
        sheep->y = 80;
        sheep->z = 5.5;
        sheep->onGround = true;
        sheep->grazeTicks = 1;
        sheep->panicTicks = 0;
        s.blocks.Write({0, 8, 79, 5}, block("grass_block"));
        a.Settle(2);
        CHECK(!sheep->sheared);
        CHECK(s.dimensions.BlockAt({0, 8, 79, 5}) == block("dirt"));
        hold(*p, "name_tag");
        p->Inventory().main[0].name = "Ruby";
        interact(a, sheepId);
        CHECK(sheep->customName == "Ruby" && p->Inventory().Held().Empty());
        CHECK(metadata(a.Take<proto::SetEntityDataPacket>(), sheepId,
                       proto::MetadataDictionaryEntryKey::Nametag));
        // Two fed cows pair, produce a single calf, and enter their cooldown.
        cow->x = 5.5;
        cow->z = 5.5;
        cow->y = 80;
        cow2->x = 5.5;
        cow2->z = 7.5;
        cow2->y = 80;
        hold(*p, "wheat", 8);
        interact(a, cowId);
        interact(a, cow2->id);
        CHECK(cow->loveTicks > 0 && cow2->loveTicks > 0);
        for (int t = 0; t < 140 && (!cow->breedCooldown || !cow2->breedCooldown); ++t) {
            s.Tick();
        }
        CHECK(cow->breedCooldown > 0 && cow2->breedCooldown > 0 && cow->loveTicks == 0 &&
              cow2->loveTicks == 0);
        int calves = 0;
        for (const auto& m : s.actors.In(kOverworld).All())
            if (std::string_view(m.def->id) == "minecraft:cow" && m.baby) {
                ++calves;
                childId = m.id;
            }
        CHECK(calves == 1);
        auto* child = s.actors.In(kOverworld).Find(childId);
        if (!child)
            return 1;
        child->x = 6.5;
        child->y = 80;
        child->z = 5.5;
        hold(*p, "bucket");
        interact(a, childId);
        CHECK(p->Inventory().Held().networkId == item("bucket"));
        hold(*p, "wheat", 2);
        const int age = child->growTicks;
        interact(a, childId);
        CHECK(child->growTicks < age - 10 && p->Inventory().Held().count == 1);
        child->growTicks = 1000;
        hold(*p, "golden_dandelion", 2);
        if (p->Inventory().Held().networkId) {
            interact(a, childId);
            CHECK(child->growthPaused && child->growTicks == 24000 && p->Inventory().Held().count == 1);
            const int left = child->growTicks;
            a.Settle(5);
            CHECK(child->growTicks == left);
            interact(a, childId);
            CHECK(child->growthPaused && p->Inventory().Held().count == 1);
            for (int i = 0; i < 40; ++i)
                s.Tick();
            child->x = 6.5;
            child->y = 80;
            child->z = 5.5;
            interact(a, childId);
            CHECK(!child->growthPaused && child->growTicks > 23990 && p->Inventory().Held().Empty());
        }
        chicken->eggTicks = 1;
        const int eggs = drops(s, "egg");
        a.Settle(2);
        CHECK(drops(s, "egg") == eggs + 1);
        // Tame using the actual packet path; probability is bounded by many attempts.
        wolf->x = 8.5;
        wolf->y = 80;
        wolf->z = 8.5;
        wolf->angry = false;
        hold(*p, "bone", 64);
        for (int i = 0; i < 64 && wolf->tameOwner.empty(); ++i)
            interact(a, wolfId);
        CHECK(wolf->tameOwner == owner && wolf->maxHealth == 40 && wolf->sitting);
        hold(*q, nullptr);
        interact(b, wolfId);
        CHECK(wolf->sitting);
        hold(*p, nullptr);
        interact(a, wolfId);
        CHECK(!wolf->sitting);
        interact(a, wolfId);
        CHECK(wolf->sitting);
        wolf->health = 10;
        hold(*p, "cooked_beef", 2);
        interact(a, wolfId);
        CHECK(wolf->health > 10 && p->Inventory().Held().count == 1);
        petHealth = wolf->health;
        cat->x = 4.5;
        cat->y = 80;
        cat->z = 8.5;
        hold(*p, "cod", 64);
        for (int i = 0; i < 64 && cat->tameOwner.empty(); ++i)
            interact(a, catId);
        CHECK(cat->tameOwner == owner && cat->maxHealth == 20 && cat->sitting);
        // Brown mooshrooms without a flower produce ordinary stew; shearing replaces
        // the actor with a cow and drops the five observed loot-table mushrooms.
        auto* shroom = spawn(s, "mooshroom", 6.5, 8.5);
        if (!shroom)
            return 1;
        shroom->variant = 1;
        shroom->customName = "Mushroom";
        const auto shroomId = shroom->id;
        hold(*p, "bowl");
        interact(a, shroomId);
        CHECK(p->Inventory().Held().networkId == item("mushroom_stew"));
        hold(*p, "shears");
        const int beforeMushrooms = drops(s, "brown_mushroom");
        interact(a, shroomId);
        CHECK(!s.actors.In(kOverworld).Find(shroomId));
        CHECK(drops(s, "brown_mushroom") == beforeMushrooms + 5);
        CHECK(p->Inventory().Held().damage == 1);
        CHECK(std::ranges::any_of(s.actors.In(kOverworld).All(), [](const Mob& m) {
            return std::string_view(m.def->id) == "minecraft:cow" && m.customName == "Mushroom";
        }));
        auto* rem = spawn(s, "pig", 3.5, 3.5);
        auto* tmp = spawn(s, "pig", 3.5, 4.5, false);
        if (!rem || !tmp)
            return 1;
        removed = rem->id;
        temporary = tmp->id;
        CHECK(s.actors.In(kOverworld).Remove(removed));
        auto* nether = s.actors.In(1).Spawn("minecraft:pig", 8.5, 80, 8.5, true);
        CHECK(nether);
        if (nether)
            netherId = nether->id;
        sheep->sheared = true;
        child->growthPaused = true;
        child->growTicks = 777;
        s.saver.Save();
        a.endpoint->Close();
        b.endpoint->Close();
        a.Settle(3);
        s.Stop();
    }
    {
        Server s(config(dir));
        std::string error;
        if (!s.Start(error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        auto* cow = s.actors.In(kOverworld).Find(cowId);
        auto* sheep = s.actors.In(kOverworld).Find(sheepId);
        auto* child = s.actors.In(kOverworld).Find(childId);
        auto* wolf = s.actors.In(kOverworld).Find(wolfId);
        auto* cat = s.actors.In(kOverworld).Find(catId);
        CHECK(cow && sheep && child && wolf && cat);
        if (!cow || !sheep || !child || !wolf || !cat)
            return 1;
        CHECK(cow->breedCooldown > 0);
        CHECK(sheep->color == 14 && sheep->sheared && sheep->customName == "Ruby");
        CHECK(child->baby && child->growthPaused && child->growTicks == 777);
        CHECK(wolf->tameOwner == owner && wolf->sitting && wolf->maxHealth == 40 &&
              std::abs(wolf->health - petHealth) < .01f);
        CHECK(cat->tameOwner == owner && cat->maxHealth == 20);
        CHECK(!s.actors.In(kOverworld).Find(removed) && !s.actors.In(kOverworld).Find(temporary));
        CHECK(s.actors.In(1).Find(netherId));
        auto* newMob = spawn(s, "pig", 3.5, 3.5);
        CHECK(newMob && newMob->id != cowId && newMob->id != childId && newMob->id != catId);
        s.Stop();
    }
    // A corrupt actor snapshot must fail startup without silently replacing
    // the stored data with an empty list, even when another dimension is valid.
    const auto dbPath = (dir / "worlds" / "Animals" / "db").string();
    const std::string key = "perlite:actors:v1:1", invalid = "corrupt snapshot";
    {
        LevelDb db;
        std::string error;
        if (!db.Open(dbPath, error)) {
            CHECK(false);
            return 1;
        }
        db.Put(key, invalid);
        CHECK(db.Commit(&error));
    }
    {
        Server s(config(dir));
        std::string error;
        CHECK(!s.Start(error));
        CHECK(error.find("saved Perlite actors") != std::string::npos);
    }
    {
        LevelDb db;
        std::string error, data;
        if (!db.Open(dbPath, error)) {
            CHECK(false);
            return 1;
        }
        CHECK(db.Get(key, data) && data == invalid);
    }
    fs::remove_all(dir);
    if (g_failed)
        return 1;
    std::printf("server_animal_gameplay_test: ok\n");
    return 0;
}
