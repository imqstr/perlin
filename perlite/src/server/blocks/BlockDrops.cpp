#include "server/blocks/BlockDrops.hpp"

#include "server/Config.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/DroppedItems.hpp"
#include "world/container/Containers.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/loot/BedrockLoot.hpp"
#include "world/loot/Loot.hpp"

#include <algorithm>

namespace perlin::server {
    BlockDrops::BlockDrops(const ServerConfig& config, const LevelBlocks& blocks, DroppedItems& items,
                           ActorWorlds& actors, Containers& containers)
        : config(config), blocks(blocks), items(items), actors(actors), containers(containers) {}

    void BlockDrops::Drop(const BlockPos& at, uint16_t block, const BreakTool& tool) {
        if (containers.DropPacked(at, block))
            return;
        const auto& registry = BlockRegistry::Instance();
        const auto& catalog = BlockCatalog::Instance();
        const std::string name = registry.Name(block);
        if (!LootTables::CanHarvest(name, tool.item) && tool.explosionRadius <= 0)
            return;
        const auto spill = [&](const ItemStack& stack) {
            std::uniform_real_distribution<double> jitter(-0.25, 0.25);
            const double x = at.x + 0.5 + jitter(rng), z = at.z + 0.5 + jitter(rng);
            const double vx = jitter(rng) * 0.4, vz = jitter(rng) * 0.4;
            items.Spawn(stack, {at.dimension, x, at.y + 0.25, z, vx, 0.2, vz});
        };
        const LootBlock view = LootTables::ViewOf(name, registry.States(block));
        const std::string key = "blocks/" + view.java;
        bedrockloot::Context native;
        native.explosionRadius = tool.explosionRadius;
        native.difficulty = config.difficulty;
        native.killedByPlayer = tool.by != nullptr;
        const auto stacks = bedrockloot::LegacyOverride(key)
                                ? std::nullopt
                                : bedrockloot::Roll("blocks/" + view.bedrock, native, rng);
        if (stacks) {
            for (const ItemStack& stack : *stacks)
                spill(stack);
        } else {
            std::vector<LootDrop> drops;
            const LootTables& loot = LootTables::Instance();
            if (loot.Has(key)) {
                LootContext ctx;
                ctx.rng = &rng;
                ctx.tool = tool.item;
                ctx.fortune = tool.fortune;
                ctx.silkTouch = tool.silkTouch;
                ctx.explosionRadius = tool.explosionRadius;
                ctx.block = view;
                ctx.attackerType = tool.by ? "minecraft:player" : "";
                ctx.neighbor = [&](int dx, int dy, int dz) {
                    const uint16_t id = blocks.Read(at.Offset(dx, dy, dz)).value_or(BlockRegistry::kAir);
                    return LootTables::ViewOf(registry.Name(id), registry.States(id));
                };
                drops = loot.Roll(key, ctx);
            } else if (const CatalogItem* item = catalog.ItemByName(name)) {
                drops.push_back({item->name, 1});
            }
            for (const LootDrop& drop : drops) {
                const CatalogItem* item = catalog.ItemByName(drop.item);
                if (!item)
                    continue;
                const int limit = std::max(1, MaxStack(item->networkId));
                for (int left = drop.count; left > 0; left -= limit) {
                    ItemStack stack;
                    stack.networkId = item->networkId;
                    stack.count = static_cast<uint16_t>(std::min(left, limit));
                    spill(stack);
                }
            }
        }
        if (tool.explosionRadius <= 0)
            actors.In(at.dimension)
                .Spawn()
                .experience(at.x + 0.5, at.y + 0.5, at.z + 0.5,
                            LootTables::BlockXp(view.java, tool.silkTouch, rng));
    }
}
