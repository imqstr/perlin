#include "test_util.hpp"
#include "support/LoopbackClient.hpp"
#include "server/Server.hpp"
#include "network/session/Session.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/storage/LevelDb.hpp"
#include "support/Actors.hpp"
#include "world/actor/component/Components.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cmath>

using namespace perlin::server;
using namespace perlin::server::testactors;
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
    entt::handle spawn(Server& s, const char* name, double x, double z, bool persistent = true) {
        const auto m =
            s.actors.In(kOverworld).Spawn().mob(std::string("minecraft:") + name, x, 80, z, persistent);
        CHECK(m);
        return m;
    }
    int colorOf(const entt::handle& m) {
        const auto* color = m.try_get<actor::Color>();
        return color ? color->value : -1;
    }
    std::string nameOf(const entt::handle& m) {
        const auto* name = m.try_get<actor::CustomName>();
        return name ? name->text : std::string();
    }
    std::string ownerOf(const entt::handle& m) {
        const auto* tamed = m.try_get<actor::Tamed>();
        return tamed ? tamed->account : std::string();
    }
    float maxHealthOf(const entt::handle& m) {
        return m.get<actor::Health>().max;
    }
    int drops(Server& s, const char* n) {
        int count = 0;
        const auto id = item(n);
        for (const auto& d : droppedItems(s))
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
        const auto cow = spawn(s, "cow", 5.5, 5.5);
        const auto cow2 = spawn(s, "cow", 5.5, 7.5);
        const auto sheep = spawn(s, "sheep", 8.5, 5.5);
        const auto chicken = spawn(s, "chicken", 9.5, 7.5);
        const auto wolf = spawn(s, "wolf", 8.5, 8.5);
        const auto cat = spawn(s, "cat", 4.5, 8.5);
        if (!cow || !cow2 || !sheep || !chicken || !wolf || !cat)
            return 1;
        cowId = idOf(cow);
        sheepId = idOf(sheep);
        wolfId = idOf(wolf);
        catId = idOf(cat);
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
        CHECK(colorOf(sheep) == 14 && p->Inventory().Held().count == 1);
        a.Take<proto::SetEntityDataPacket>();
        hold(*p, "shears");
        const int wool = drops(s, "red_wool");
        interact(a, sheepId);
        CHECK(sheep.all_of<actor::Sheared>());
        CHECK(p->Inventory().Held().damage == 1);
        CHECK(drops(s, "red_wool") - wool >= 1 && drops(s, "red_wool") - wool <= 3);
        CHECK(metadata(a.Take<proto::SetEntityDataPacket>(), sheepId,
                       proto::MetadataDictionaryEntryKey::Flags));
        const int after = drops(s, "red_wool");
        interact(a, sheepId);
        CHECK(p->Inventory().Held().damage == 1 && drops(s, "red_wool") == after);
        place(sheep, 8.5, 80, 5.5);
        sheep.emplace_or_replace<actor::OnGround>();
        sheep.emplace_or_replace<actor::Grazing>(1);
        sheep.remove<actor::Panicking>();
        s.blocks.Write({0, 8, 79, 5}, block("grass_block"));
        a.Settle(2);
        CHECK(!sheep.all_of<actor::Sheared>());
        CHECK(s.dimensions.BlockAt({0, 8, 79, 5}) == block("dirt"));
        hold(*p, "name_tag");
        p->Inventory().main[0].name = "Ruby";
        interact(a, sheepId);
        CHECK(nameOf(sheep) == "Ruby" && p->Inventory().Held().Empty());
        CHECK(metadata(a.Take<proto::SetEntityDataPacket>(), sheepId,
                       proto::MetadataDictionaryEntryKey::Nametag));
        // Two fed cows pair, produce a single calf, and enter their cooldown.
        place(cow, 5.5, 80, 5.5);
        place(cow2, 5.5, 80, 7.5);
        hold(*p, "wheat", 8);
        interact(a, cowId);
        interact(a, idOf(cow2));
        CHECK(cow.all_of<actor::InLove>() && cow2.all_of<actor::InLove>());
        for (int t = 0;
             t < 140 && (!ticksOf<actor::BreedCooldown>(cow) || !ticksOf<actor::BreedCooldown>(cow2)); ++t) {
            s.Tick();
        }
        CHECK(ticksOf<actor::BreedCooldown>(cow) > 0 && ticksOf<actor::BreedCooldown>(cow2) > 0);
        CHECK(!cow.all_of<actor::InLove>() && !cow2.all_of<actor::InLove>());
        int calves = 0;
        for (const auto& m : s.actors.In(kOverworld).All())
            if (isType(m, "minecraft:cow") && m.all_of<actor::Baby>()) {
                ++calves;
                childId = idOf(m);
            }
        CHECK(calves == 1);
        const auto child = s.actors.In(kOverworld).Find(childId);
        if (!child)
            return 1;
        auto& baby = child.get<actor::Baby>();
        place(child, 6.5, 80, 5.5);
        hold(*p, "bucket");
        interact(a, childId);
        CHECK(p->Inventory().Held().networkId == item("bucket"));
        hold(*p, "wheat", 2);
        const int age = baby.growTicks;
        interact(a, childId);
        CHECK(baby.growTicks < age - 10 && p->Inventory().Held().count == 1);
        baby.growTicks = 1000;
        hold(*p, "golden_dandelion", 2);
        if (p->Inventory().Held().networkId) {
            interact(a, childId);
            CHECK(child.all_of<actor::GrowthPaused>() && baby.growTicks == 24000 &&
                  p->Inventory().Held().count == 1);
            const int left = baby.growTicks;
            a.Settle(5);
            CHECK(baby.growTicks == left);
            interact(a, childId);
            CHECK(child.all_of<actor::GrowthPaused>() && p->Inventory().Held().count == 1);
            for (int i = 0; i < 40; ++i)
                s.Tick();
            place(child, 6.5, 80, 5.5);
            interact(a, childId);
            CHECK(!child.all_of<actor::GrowthPaused>() && baby.growTicks > 23990 &&
                  p->Inventory().Held().Empty());
        }
        chicken.get<actor::LaysEggs>().ticks = 1;
        const int eggs = drops(s, "egg");
        a.Settle(2);
        CHECK(drops(s, "egg") == eggs + 1);
        // Tame using the actual packet path; probability is bounded by many attempts.
        place(wolf, 8.5, 80, 8.5);
        wolf.remove<actor::Target>();
        hold(*p, "bone", 64);
        for (int i = 0; i < 64 && ownerOf(wolf).empty(); ++i)
            interact(a, wolfId);
        CHECK(ownerOf(wolf) == owner && maxHealthOf(wolf) == 40 && wolf.all_of<actor::Sitting>());
        hold(*q, nullptr);
        interact(b, wolfId);
        CHECK(wolf.all_of<actor::Sitting>());
        hold(*p, nullptr);
        interact(a, wolfId);
        CHECK(!wolf.all_of<actor::Sitting>());
        interact(a, wolfId);
        CHECK(wolf.all_of<actor::Sitting>());
        wolf.get<actor::Health>().current = 10;
        hold(*p, "cooked_beef", 2);
        interact(a, wolfId);
        CHECK(wolf.get<actor::Health>().current > 10 && p->Inventory().Held().count == 1);
        petHealth = wolf.get<actor::Health>().current;
        place(cat, 4.5, 80, 8.5);
        hold(*p, "cod", 64);
        for (int i = 0; i < 64 && ownerOf(cat).empty(); ++i)
            interact(a, catId);
        CHECK(ownerOf(cat) == owner && maxHealthOf(cat) == 20 && cat.all_of<actor::Sitting>());
        // Brown mooshrooms without a flower produce ordinary stew; shearing replaces
        // the actor with a cow and drops the five observed loot-table mushrooms.
        const auto shroom = spawn(s, "mooshroom", 6.5, 8.5);
        if (!shroom)
            return 1;
        shroom.emplace_or_replace<actor::Variant>(1);
        shroom.emplace<actor::CustomName>("Mushroom");
        const auto shroomId = idOf(shroom);
        hold(*p, "bowl");
        interact(a, shroomId);
        CHECK(p->Inventory().Held().networkId == item("mushroom_stew"));
        hold(*p, "shears");
        const int beforeMushrooms = drops(s, "brown_mushroom");
        interact(a, shroomId);
        CHECK(!s.actors.In(kOverworld).Find(shroomId));
        CHECK(drops(s, "brown_mushroom") == beforeMushrooms + 5);
        CHECK(p->Inventory().Held().damage == 1);
        CHECK(std::ranges::any_of(s.actors.In(kOverworld).All(), [](const auto& m) {
            return isType(m, "minecraft:cow") && nameOf(m) == "Mushroom";
        }));
        // Four seconds of fire take four points, and nothing from what lives in fire.
        const auto burned = spawn(s, "cow", 11.5, 11.5), blaze = spawn(s, "blaze", 12.5, 11.5);
        const float before = burned.get<actor::Health>().current;
        s.actors.In(kOverworld).Combat().ignite(burned, 80);
        s.actors.In(kOverworld).Combat().ignite(blaze, 80);
        CHECK(!blaze.all_of<actor::Burning>());
        s.actors.In(kOverworld).Spawn().remove(blaze);
        a.Settle(30);
        CHECK(burned.all_of<actor::Burning>() && burned.get<actor::Health>().current == before - 2);
        a.Settle(60);
        CHECK(!burned.all_of<actor::Burning>() && burned.get<actor::Health>().current == before - 4);
        s.actors.In(kOverworld).Spawn().remove(burned);
        const auto rem = spawn(s, "pig", 3.5, 3.5);
        const auto tmp = spawn(s, "pig", 3.5, 4.5, false);
        if (!rem || !tmp)
            return 1;
        removed = idOf(rem);
        temporary = idOf(tmp);
        CHECK(s.actors.In(kOverworld).Remove(removed));
        const auto nether = s.actors.In(1).Spawn().mob("minecraft:pig", 8.5, 80, 8.5);
        CHECK(nether);
        if (nether)
            netherId = idOf(nether);
        sheep.emplace_or_replace<actor::Sheared>();
        child.emplace_or_replace<actor::GrowthPaused>();
        baby.growTicks = 777;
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
        const auto cow = s.actors.In(kOverworld).Find(cowId);
        const auto sheep = s.actors.In(kOverworld).Find(sheepId);
        const auto child = s.actors.In(kOverworld).Find(childId);
        const auto wolf = s.actors.In(kOverworld).Find(wolfId);
        const auto cat = s.actors.In(kOverworld).Find(catId);
        CHECK(cow && sheep && child && wolf && cat);
        if (!cow || !sheep || !child || !wolf || !cat)
            return 1;
        CHECK(ticksOf<actor::BreedCooldown>(cow) > 0);
        CHECK(colorOf(sheep) == 14 && sheep.all_of<actor::Sheared>() && nameOf(sheep) == "Ruby");
        CHECK((child.all_of<actor::Baby, actor::GrowthPaused>()));
        CHECK(child.get<actor::Baby>().growTicks == 777);
        CHECK(ownerOf(wolf) == owner && wolf.all_of<actor::Sitting>() && maxHealthOf(wolf) == 40 &&
              std::abs(wolf.get<actor::Health>().current - petHealth) < .01f);
        CHECK(ownerOf(cat) == owner && maxHealthOf(cat) == 20);
        CHECK(!s.actors.In(kOverworld).Find(removed) && !s.actors.In(kOverworld).Find(temporary));
        CHECK(s.actors.In(1).Find(netherId));
        const auto newMob = spawn(s, "pig", 3.5, 3.5);
        CHECK(newMob && idOf(newMob) != cowId && idOf(newMob) != childId && idOf(newMob) != catId);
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
