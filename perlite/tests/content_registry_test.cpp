#include "test_util.hpp"
#include "support/ServerAccess.hpp"
#include "server/Server.hpp"
#include "server/vanilla/CreativeCatalog.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/loot/Loot.hpp"
#include <algorithm>
#include <limits>

using namespace perlin::server;
using namespace perlin::server::testaccess;
namespace net = perlin::net;
namespace proto = perlin::proto;
using perlin::kMinY;
using perlin::BlockRegistry;

int main(int argc, char** argv) {
    ServerConfig config;
    config.generator = "flat";
    config.worldStorage = "none";
    config.loopbackOnly = true;
    config.maxThreads = 2;
    config.hostPluginsProvided = true;
    if (argc > 1)
        config.hostPlugins.push_back({"content_server", argv[1],
                                      R"({"target":"server","permissions":["world"]})",
                                      static_cast<uint32_t>(abi::Permission::World)});
    Server server(config);
    std::string error;
    if (!server.Start(error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    const std::string owner = "test", other = "other", path;
    PluginCall ctx{owner, path}, outsider{other, path};
    auto& catalog = BlockCatalog::Instance();
    CHECK(!server.dimensions.Valid(kCustom));
    if (argc > 1) {
        const auto* guestItem = catalog.ItemByName("sample:sword");
        if (!guestItem || MaxDurability(guestItem->networkId) != 2400)
            return 1;
        const auto& body = server.itemPackets.registry;
        net::ReadStream reader(body.data(), body.size());
        proto::ItemRegistryPacket registry;
        CHECK(Read(reader, registry) && reader.remaining() == 0);
        CHECK(std::ranges::any_of(registry.itemstates, [&](const auto& entry) {
            return entry.name == guestItem->name && entry.runtimeId == guestItem->networkId &&
                   entry.componentBased && !entry.nbt.bytes.empty();
        }));
        CHECK(catalog.CreativeEntryOf(guestItem->networkId) != 0);
    }
    abi::ContentItem sword;
    sword.id = "test:ruby_sword";
    sword.base = "diamond_sword";
    sword.displayName = "Ruby Sword";
    sword.icon = "ruby_sword";
    sword.durability = 3000;
    sword.attack = 15;
    // Mods that run fix the items that every player knows.
    if (argc > 1) {
        CHECK(!Call<abi::Op::ContentItemRegister>(server, ctx, sword));
    }
    catalog.ClearContentAliases();
    abi::ContentDimension realm{"test:realm", {{"stone", 5}}};
    CHECK(Call<abi::Op::ContentDimensionRegister>(server, ctx, realm));
    CHECK(!Call<abi::Op::ContentDimensionRegister>(server, outsider, realm));
    CHECK(server.dimensions.Valid(kCustom));
    CHECK(server.dimensions.World(kCustom).Load({0, 0}));
    CHECK(server.dimensions.BlockAt({kCustom, 0, kMinY + 4, 0}) == catalog.DefaultBlock("stone"));
    CHECK(server.dimensions.BlockAt({kCustom, 0, kMinY + 5, 0}) == BlockRegistry::kAir);
    CHECK(Call<abi::Op::ContentItemRegister>(server, ctx, sword));
    CHECK(!Call<abi::Op::ContentItemRegister>(server, outsider, sword));
    auto item = catalog.ItemByName(sword.id);
    if (!item || !item->custom)
        return 1;
    const auto id = item->networkId;
    CHECK(id != catalog.ItemByName("minecraft:diamond_sword")->networkId);
    CHECK(MaxStack(id) == 1 && MaxDurability(id) == 3000);
    CHECK(item->custom->attack == 15);
    CHECK(item->custom->ItemComponents(*item).size() > 40);
    ItemStack original;
    original.networkId = id;
    original.count = 1;
    original.damage = 900;
    auto saved = ItemToNbt(original, 1);
    CHECK(saved.String("Name") == sword.id);
    CHECK(Call<abi::Op::ContentUnregister>(server, ctx, {"item", sword.id}));
    CHECK(!catalog.ItemById(id));
    CHECK(Call<abi::Op::ContentItemRegister>(server, ctx, sword));
    ItemStack restored;
    CHECK(ItemFromNbt(saved, nullptr, restored));
    CHECK(restored.networkId == id && restored.damage == 900);
    sword.attack = std::numeric_limits<float>::quiet_NaN();
    CHECK(!Call<abi::Op::ContentItemRegister>(server, ctx, sword));
    abi::ContentBlock machine;
    machine.id = "test:forge";
    machine.base = "barrel";
    machine.hardness = 8;
    machine.light = 12;
    machine.drops.push_back({sword.id, 1, 1, 1});
    CHECK(Call<abi::Op::ContentBlockRegister>(server, ctx, machine));
    CHECK(LootTables::Hardness(machine.id) == 8);
    CHECK(LootTables::Instance().Has("blocks/test:forge"));
    LootContext context;
    std::mt19937 random{4};
    context.rng = &random;
    auto drops = LootTables::Instance().Roll("blocks/test:forge", context);
    CHECK(drops.size() == 1 && drops[0].item == sword.id);
    const auto block = catalog.DefaultBlock(machine.id);
    CHECK(block != catalog.DefaultBlock("barrel"));
    CHECK(BlockRegistry::Instance().Name(block) == machine.id);
    CHECK(catalog.Resolve(catalog.StateText(block)) == block);
    CHECK(catalog.PlacementBlockForItem(*catalog.ItemByName(machine.id), 0) == block);
    auto creative = BuildCreativeContent(catalog);
    CHECK(std::ranges::any_of(creative.entries, [id](auto entry) {
        return entry.networkId == id;
    }));
    CHECK(server.dimensions.World(0).Load({0, 0}));
    CHECK(Put(server, 1, 60, 1, machine.id));
    abi::MachinePosition pos{abi::Dimension::Overworld, 1, 60, 1};
    CHECK(!Call<abi::Op::MachineRead>(server, outsider, pos));
    CHECK(!Call<abi::Op::MachineWrite>(server, ctx, {pos, "bad", 0, {sword.id, 2, 0}}));
    CHECK(Call<abi::Op::MachineWrite>(server, ctx, {pos, "fuel=20", 0, {sword.id, 1, 3}}));
    auto state = Call<abi::Op::MachineRead>(server, ctx, pos);
    CHECK(state && state->slots.size() == 27 && state->slots[0].name == sword.id && state->data == "fuel=20");
    abi::ChunkFeature feature;
    feature.id = "test:vein";
    feature.dimension = abi::Dimension::Overworld;
    feature.minY = feature.maxY = 10;
    feature.attempts = 1;
    feature.blocks = {{{0, 0, 0}, machine.id}, {{1, 0, 0}, machine.id}};
    CHECK(Call<abi::Op::ChunkFeatureRegister>(server, ctx, feature));
    CHECK(!Call<abi::Op::ChunkFeatureRegister>(server, outsider, feature));
    feature.blocks.front().offset.x = 16;
    CHECK(!Call<abi::Op::ChunkFeatureRegister>(server, ctx, feature));
    ChunkColumn a, b;
    server.content.OnNewChunk(0, {2, -3}, a);
    server.content.OnNewChunk(0, {2, -3}, b);
    int count = 0;
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) {
            CHECK(a.Get(x, 10, z) == b.Get(x, 10, z));
            count += a.Get(x, 10, z) == block;
        }
    CHECK(count == 2);
    server.Stop();
    catalog.ClearContentAliases();
    CHECK(!catalog.ItemByName(machine.id) && !catalog.ItemByName(sword.id));
    return g_failed ? 1 : 0;
}
