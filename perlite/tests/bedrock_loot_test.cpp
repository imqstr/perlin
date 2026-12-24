#include "test_util.hpp"
#include "support/LoopbackClient.hpp"
#include "network/session/Session.hpp"
#include "server/Server.hpp"
#include "world/loot/BedrockLoot.hpp"
#include "world/loot/Loot.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "support/Actors.hpp"
#include "world/actor/component/Burning.hpp"
#include "world/actor/component/Color.hpp"
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>

using namespace perlin::server;
using namespace perlin::server::testactors;
namespace proto = perlin::proto;
namespace fs = std::filesystem;
namespace bl = perlin::server::bedrockloot;
static std::string name(int16_t id) {
    const auto* c = BlockCatalog::Instance().ItemById(id);
    return c ? c->name : "";
}
static int count(const std::vector<ItemStack>& drops, const char* n) {
    int c = 0;
    for (const auto& d : drops)
        if (name(d.networkId) == std::string("minecraft:") + n)
            c += d.count;
    return c;
}
static void write(const fs::path& root, std::string key, std::string contents) {
    auto p = root / "loot_tables" / (key + ".json");
    fs::create_directories(p.parent_path());
    std::ofstream(p) << contents;
}
static std::vector<ItemStack> rolls(std::string key, const bl::Context& c, std::mt19937& rng) {
    auto out = bl::Roll(key, c, rng);
    CHECK(out.has_value());
    return out ? *out : std::vector<ItemStack>{};
}
int main(int argc, char** argv) {
    const bool pack = argc > 1 && std::string(argv[1]) == "--pack";
    const auto dir =
        fs::temp_directory_path() /
        ("perlite_loot_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path p;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(p, ec);
        }
    } cleanup{dir};
    ServerConfig cfg;
    cfg.generator = "flat";
    cfg.loopbackOnly = true;
    cfg.worldStorage = "none";
    cfg.dataDir = (dir / "world").string();
    cfg.maxThreads = 2;
    Server s(cfg);
    std::string err;
    if (!s.Start(err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    s.rules.Set("domobspawning", 0);
    std::mt19937 rng(42);
    bl::Context ctx;
    if (pack) {
        const char* fixture = std::getenv("PERLITE_VANILLA_PACK");
        if (!fixture || !*fixture) {
            std::fprintf(stderr, "Set PERLITE_VANILLA_PACK to an offline reference fixture\n");
            return 1;
        }
        auto coverage = bl::Load(fixture);
        std::printf("pack native loot tables: %zu / %zu\n", coverage.supported, coverage.read);
        CHECK(coverage.read >= 300 && coverage.supported >= 100);
        for (int i = 0; i < 128; ++i) {
            ctx.burning = false;
            auto cow = rolls("entities/cow", ctx, rng);
            CHECK(count(cow, "beef") >= 1 && count(cow, "beef") <= 3 && count(cow, "leather") <= 2);
            ctx.burning = true;
            auto cooked = rolls("entities/cow", ctx, rng);
            CHECK(count(cooked, "cooked_beef") >= 1 && count(cooked, "cooked_beef") <= 3 &&
                  count(cooked, "beef") == 0);
            ctx.color = 14;
            auto sheep = rolls("entities/sheep", ctx, rng);
            CHECK(count(sheep, "red_wool") == 1 && count(sheep, "cooked_mutton") >= 1 &&
                  count(sheep, "cooked_mutton") <= 2);
            auto sheared = rolls("entities/sheep_sheared", ctx, rng);
            CHECK(count(sheared, "red_wool") == 0 && count(sheared, "cooked_mutton") >= 1);
            auto slab = rolls("blocks/red_wool_double_slab", ctx, rng);
            CHECK(count(slab, "red_wool_slab") == 2);
            auto chest = rolls("chests/spawn_bonus_chest", ctx, rng);
            CHECK(count(chest, "stone_axe") + count(chest, "wooden_axe") == 1 &&
                  count(chest, "stone_pickaxe") + count(chest, "wooden_pickaxe") == 1);
            CHECK(count(chest, "apple") >= 1 && count(chest, "apple") <= 2 && count(chest, "bread") >= 1 &&
                  count(chest, "bread") <= 2);
        }
        // Sample each schema-supported table. Runtime item aliases and context-dependent
        // functions are audited separately from schema coverage.
        size_t tested = 0, complete = 0, rollsFailed = 0;
        const auto lootRoot = fs::path(fixture) / "loot_tables";
        for (const auto& file : fs::recursive_directory_iterator(lootRoot)) {
            if (!file.is_regular_file() || file.path().extension() != ".json")
                continue;
            auto key = file.path().lexically_relative(lootRoot).generic_string();
            key.resize(key.size() - 5);
            if (!bl::Supported(key))
                continue;
            ++tested;
            int failures = 0;
            for (int j = 0; j < 64; ++j) {
                bl::Context sample;
                sample.killedByPlayer = j % 2 == 0;
                sample.burning = j % 2 == 1;
                sample.looting = j % 4;
                sample.difficulty = j % 4;
                sample.color = j % 16;
                sample.variant = j % 3;
                sample.markVariant = j % 5 - 1;
                std::mt19937 independent(static_cast<unsigned>(42 + j));
                if (!bl::Roll(key, sample, independent))
                    ++failures;
            }
            if (failures) {
                rollsFailed += failures;
                std::printf("loot audit unresolved: %s (%d/64)\n", key.c_str(), failures);
            } else
                ++complete;
        }
        CHECK(tested == coverage.supported);
        CHECK(rollsFailed == 0);
        std::printf("loot audit: %zu/%zu tables completed all 64 samples; %zu failed rolls\n", complete,
                    tested, rollsFailed);
        // Exercise the actual server mob death path with the pack, not only the evaluator.
        const auto sheep = s.actors.In(kOverworld).Spawn().mob("minecraft:sheep", 4.5, 80, 4.5);
        CHECK(sheep);
        if (sheep) {
            sheep.emplace_or_replace<actor::Color>(14);
            sheep.emplace<actor::Burning>();
            const auto start = droppedItems(s).size();
            s.actors.In(kOverworld).Combat().die(sheep, nullptr);
            std::vector<ItemStack> drops;
            for (size_t i = start; i < droppedItems(s).size(); ++i)
                drops.push_back(droppedItems(s)[i].stack);
            CHECK(count(drops, "red_wool") == 1 && count(drops, "cooked_mutton") >= 1 &&
                  count(drops, "cooked_mutton") <= 2);
        }
    }
    const auto root = dir / "pack";
    write(
        root, "entities/cow",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:diamond","functions":[{"function":"set_count","count":3}]}]}]})");
    write(
        root, "blocks/red_wool_double_slab",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:red_wool_slab","functions":[{"function":"set_count","count":2}]}]}]})");
    write(root, "empty", "{}");
    write(root, "entities/no_loot", "{}");
    write(
        root, "gameplay/inner",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:wool","functions":[{"function":"minecraft:set_data_from_color_index"}]}]}]})");
    write(
        root, "gameplay/nested",
        R"({"pools":[{"rolls":1,"entries":[{"type":"loot_table","name":"loot_tables/gameplay/inner.json","functions":[{"function":"set_count","count":3}]}]},{"rolls":1,"conditions":[{"condition":"killed_by_player_or_pets"}],"entries":[{"type":"item","name":"minecraft:muttonRaw","functions":[{"function":"set_count","count":2},{"function":"furnace_smelt","conditions":[{"condition":"entity_properties","entity":"this","properties":{"on_fire":true}}]}]}]}]})");
    write(
        root, "gameplay/metadata",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:potion","functions":[{"function":"set_potion","id":"strong_regeneration"}]}]},{"rolls":1,"entries":[{"type":"item","name":"minecraft:ominous_bottle","functions":[{"function":"set_ominous_bottle_amplifier","amplifier":3}]}]},{"rolls":1,"entries":[{"type":"item","name":"minecraft:book","functions":[{"function":"specific_enchants","enchants":[{"id":"sharpness","level":3}]}]}]},{"rolls":1,"entries":[{"type":"item","name":"minecraft:diamond_chestplate","functions":[{"function":"set_armor_trim","material":"copper","pattern":"bolt"}]}]},{"rolls":1,"entries":[{"type":"item","name":"minecraft:bucket","functions":[{"function":"set_count","count":33}]}]},{"rolls":1,"entries":[{"type":"item","name":"minecraft:diamond_pickaxe","functions":[{"function":"set_damage","damage":0.25}]}]}]})");
    write(
        root, "gameplay/weighted",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:diamond","weight":1},{"type":"empty","weight":9}]}]})");
    write(
        root, "gameplay/unsupported",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:diamond","functions":[{"function":"not_implemented"}]}]}]})");
    write(
        root, "gameplay/cycle",
        R"({"pools":[{"rolls":1,"entries":[{"type":"loot_table","name":"loot_tables/gameplay/cycle.json"}]}]})");
    write(
        root, "gameplay/missing",
        R"({"pools":[{"rolls":1,"entries":[{"type":"loot_table","name":"loot_tables/gameplay/nonexistent.json"}]}]})");
    write(
        root, "gameplay/bad_item",
        R"({"pools":[{"rolls":1,"entries":[{"type":"item","name":"minecraft:this_item_does_not_exist"}]}]})");
    write(
        root, "chests/generated",
        R"({"pools":[{"rolls":1,"entries":[{"type":"loot_table","name":"loot_tables/gameplay/metadata.json"}]}]})");
    auto coverage = bl::Load(root.string());
    CHECK(coverage.read == 13 && coverage.supported == 10);
    CHECK(bl::EntityTable("minecraft:slime", false, 1, 2) == "empty" &&
          bl::EntityTable("minecraft:magma_cube", false, 0, 1) == "empty");
    ctx = {};
    ctx.color = 14;
    auto out = rolls("loot_tables/gameplay/nested.json", ctx, rng);
    CHECK(count(out, "red_wool") == 3 && count(out, "mutton") == 0);
    ctx.burning = true;
    ctx.killedByPlayer = true;
    out = rolls("gameplay/nested", ctx, rng);
    CHECK(count(out, "red_wool") == 3 && count(out, "cooked_mutton") == 2);
    ctx.killedByPlayer = false;
    ctx.killedByPet = true;
    out = rolls("gameplay/nested", ctx, rng);
    CHECK(count(out, "cooked_mutton") == 2);
    CHECK(rolls("empty", ctx, rng).empty() && rolls("entities/no_loot", ctx, rng).empty());
    auto before = rng;
    for (auto key : {"gameplay/unsupported", "gameplay/cycle", "gameplay/missing", "gameplay/bad_item"}) {
        CHECK(!bl::Roll(key, ctx, rng));
        CHECK(rng == before);
    }
    out = rolls("gameplay/metadata", ctx, rng);
    CHECK(count(out, "bucket") == 33);
    for (const auto& d : out) {
        const auto n = name(d.networkId);
        if (n == "minecraft:potion")
            CHECK(d.meta == 30);
        if (n == "minecraft:ominous_bottle")
            CHECK(d.meta == 3);
        if (n == "minecraft:enchanted_book")
            CHECK(d.Enchant(9) == 3);
        if (n == "minecraft:diamond_chestplate")
            CHECK(d.trimMaterial == "copper" && d.trimPattern == "bolt");
        if (n == "minecraft:bucket")
            CHECK(d.count <= 16);
        if (n == "minecraft:diamond_pickaxe")
            CHECK(d.damage == 1170 && MaxDurability(d.networkId) == 1561);
        ItemStack saved;
        CHECK(ItemFromNbt(ItemToNbt(d, 0), nullptr, saved) && saved.Same(d) && saved.count == d.count);
    }
    CHECK(count(out, "enchanted_book") == 1 && count(out, "potion") == 1 &&
          count(out, "ominous_bottle") == 1 && count(out, "diamond_chestplate") == 1 &&
          count(out, "diamond_pickaxe") == 1);
    // Exercise a generated chest through the normal chunk-ready path and actual container UI.
    {
        testclient::Client client(s, "LootTest");
        testclient::Join(client, 2);
        client.Send(proto::SetLocalPlayerAsInitializedPacket{});
        client.Settle(6);
        auto* player = s.players.FindByName(client.name);
        CHECK(player && player->InGame());
        if (!player)
            return 1;
        player->Teleport(325.5, 81.62, 327.5);
        auto entry = s.dimensions.World(kOverworld).Load({20, 20});
        CHECK(entry);
        if (!entry)
            return 1;
        entry->column.Set(5, 80, 5, BlockCatalog::Instance().DefaultBlock("minecraft:chest"));
        entry->column.generated.push_back({GeneratedExtra::Loot, 325, 80, 325, "chests/generated"});
        s.Tick();
        CHECK(s.dimensions.BlockAt({0, 325, 80, 325}) ==
              BlockCatalog::Instance().DefaultBlock("minecraft:chest"));
        CHECK(s.blockUse.Use(*player, {kOverworld, 325, 80, 325}));
        auto& items = player->Inventory().container;
        CHECK(count(items, "bucket") == 33 && count(items, "enchanted_book") == 1 &&
              count(items, "diamond_pickaxe") == 1);
        for (const auto& d : items)
            if (name(d.networkId) == "minecraft:diamond_pickaxe")
                CHECK(d.damage == 1170);
        s.windows.Close(*player);
    }
    int hits = 0;
    for (int i = 0; i < 2000; ++i)
        hits += count(rolls("gameplay/weighted", ctx, rng), "diamond");
    CHECK(hits >= 140 && hits <= 260);
    // Native mob death and block drops must dispatch to the actual server item entity list.
    auto cow = s.actors.In(kOverworld).Spawn().mob("minecraft:cow", 4.5, 80, 4.5);
    CHECK(cow);
    if (cow) {
        const size_t start = droppedItems(s).size();
        s.actors.In(kOverworld).Combat().die(cow, nullptr);
        CHECK(droppedItems(s).size() == start + 1 &&
              name(droppedItems(s).back().stack.networkId) == "minecraft:diamond" &&
              droppedItems(s).back().stack.count == 3);
    }
    const auto slab = BlockCatalog::Instance().DefaultBlock("minecraft:red_wool_double_slab");
    CHECK(slab != 0);
    s.drops.Drop({0, 5, 80, 5}, slab);
    CHECK(name(droppedItems(s).back().stack.networkId) == "minecraft:red_wool_slab" &&
          droppedItems(s).back().stack.count == 2);
    std::string error;
    CHECK(LootTables::Instance().Override(
        "entities/cow",
        R"({"pools":[{"rolls":1,"entries":[{"type":"minecraft:item","name":"minecraft:gold_ingot"}]}]})",
        error));
    CHECK(!bl::Roll("entities/cow", ctx, rng));
    cow = s.actors.In(kOverworld).Spawn().mob("minecraft:cow", 4.5, 80, 4.5);
    CHECK(cow);
    if (cow) {
        s.actors.In(kOverworld).Combat().die(cow, nullptr);
        CHECK(name(droppedItems(s).back().stack.networkId) == "minecraft:gold_ingot");
    }
    CHECK(LootTables::Instance().Override("entities/cow", "", error));
    CHECK(bl::Roll("entities/cow", ctx, rng).has_value());
    const size_t old = droppedItems(s).size();
    s.rules.Set("domobloot", 0);
    cow = s.actors.In(kOverworld).Spawn().mob("minecraft:cow", 4.5, 80, 4.5);
    CHECK(cow);
    if (cow)
        s.actors.In(kOverworld).Combat().die(cow, nullptr);
    CHECK(droppedItems(s).size() == old);
    s.Stop();
    std::printf(
        "Native loot dispatch, nested tables, conditions, metadata, weighted pools, invalid definitions, legacy overrides and drop integration: %d failures\n",
        g_failed);
    return g_failed ? 1 : 0;
}
