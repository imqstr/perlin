#include "plugin/api/Ops.hpp"

#include "plugin/ContentRegistry.hpp"
#include "plugin/WorldApiPolicy.hpp"
#include "server/Config.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/WorldSaver.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/storage/WorldStorage.hpp"
#include "world/loot/Loot.hpp"
#include "util/JsonText.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::api {
    using abi::Op;

    namespace {
        std::string Quote(const std::string& text) {
            return "\"" + perlin::json::Escape(text) + "\"";
        }
        bool ValidDrops(const std::vector<abi::ContentDrop>& drops) {
            return drops.size() <= 128 && std::ranges::all_of(drops, [](const auto& drop) {
                       return !drop.item.empty() && drop.item.size() <= 128 && drop.min <= drop.max &&
                              drop.max <= 256 && std::isfinite(drop.chance) && drop.chance >= 0 &&
                              drop.chance <= 1;
                   });
        }
        std::string DropsJson(const std::vector<abi::ContentDrop>& drops) {
            std::string pools = "{\"pools\":[";
            for (size_t i = 0; i < drops.size(); i++) {
                const abi::ContentDrop& d = drops[i];
                if (i)
                    pools += ',';
                pools += "{\"rolls\":1,\"conditions\":[{\"condition\":\"random_chance\",\"chance\":" +
                         std::to_string(d.chance) +
                         "}],\"entries\":[{\"type\":\"item\",\"name\":" + Quote(d.item) +
                         ",\"functions\":[{\"function\":\"set_count\",\"count\":{\"min\":" +
                         std::to_string(d.min) + ",\"max\":" + std::to_string(std::max(d.min, d.max)) +
                         "}}]}]}";
            }
            return pools + "]}";
        }
        // No drops takes the table away.
        void SetDrops(const std::string& folder, const std::string& id,
                      const std::vector<abi::ContentDrop>& drops) {
            std::string error;
            LootTables::Instance().Override(folder + id, drops.empty() ? "" : DropsJson(drops), error);
        }
    }

    void AddContentOps(Ops& ops, ContentRegistry& content, Dimensions& dimensions, const WorldSaver& saver) {
        ops.Handle<Op::ContentEntityRegister>([&](PluginCall& c,
                                                  const abi::ContentEntity& r) -> Result<void> {
            if (!worldapi::ContentId(r.id))
                return Fail(Status::BadArguments);
            if (!content.MayRegister("entity", r.id, c.plugin))
                return Fail(Status::Denied);
            if (!std::isfinite(r.health) || !std::isfinite(r.width) || !std::isfinite(r.height) ||
                !std::isfinite(r.speed) || !std::isfinite(r.attack) || r.health < 0 || r.health > 2048 ||
                r.width < 0 || r.width > 16 || r.height < 0 || r.height > 16 || r.speed < 0 || r.speed > 4 ||
                r.attack < 0 || r.attack > 2048 || !ValidDrops(r.drops) || r.spawns.size() > 64)
                return Fail(Status::BadArguments);
            const MobType* t = MobRegistry::Instance().AddContent(
                r.id, FullName(r.base), r.clientBase.empty() ? "" : FullName(r.clientBase), r.health, r.width,
                r.height, r.speed, r.attack);
            if (!t)
                return Fail(Status::NotFound);
            SetDrops("entities/", r.id, r.drops);
            content.Put(r);
            content.Register({"entity", r.id, c.plugin,
                              "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) +
                                  ",\"health\":" + std::to_string(t->def.health) +
                                  ",\"width\":" + std::to_string(t->def.width) +
                                  ",\"height\":" + std::to_string(t->def.height) + "}"});
            return {};
        });
        ops.Handle<Op::ContentItemRegister>([&](PluginCall& c, const abi::ContentItem& r) -> Result<void> {
            auto& catalog = BlockCatalog::Instance();
            if (catalog.ContentLocked())
                return Fail(Status::Denied);
            const auto* base = catalog.ItemByName(FullName(r.base));
            if (!worldapi::ContentId(r.id) || !base || base->custom || r.maxStack > 255 ||
                r.durability > 32767 || r.displayName.size() > 512 || r.icon.size() > 256 ||
                !std::isfinite(r.attack) || r.attack < 0 || r.attack > 100000 || r.food < 0 || r.food > 20 ||
                !std::isfinite(r.saturation) || r.saturation < 0 || r.saturation > 20)
                return Fail(Status::BadArguments);
            if (!content.MayRegister("item", r.id, c.plugin))
                return Fail(Status::Denied);
            auto properties = std::make_shared<ModItemProperties>();
            properties->base = base->name;
            properties->displayName = r.displayName;
            properties->icon = r.icon;
            properties->attack = r.attack;
            properties->nutrition = r.food;
            properties->saturation = r.saturation;
            CatalogItem item;
            item.name = r.id;
            item.block = false;
            item.maxStack = r.maxStack ? static_cast<int>(r.maxStack) : MaxStack(base->networkId);
            item.maxDurability =
                r.durability ? static_cast<int>(r.durability) : MaxDurability(base->networkId);
            item.custom = properties;
            if (!catalog.RegisterContent(std::move(item)))
                return Fail(Status::BadArguments);
            content.Register({"item", r.id, c.plugin,
                              "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) +
                                  ",\"name\":" + Quote(r.displayName) + ",\"icon\":" + Quote(r.icon) + "}"});
            return {};
        });
        ops.Handle<Op::ContentBlockRegister>([&](PluginCall& c, const abi::ContentBlock& r) -> Result<void> {
            auto& catalog = BlockCatalog::Instance();
            if (catalog.ContentLocked())
                return Fail(Status::Denied);
            if (!worldapi::ContentId(r.id) || !catalog.Knows(FullName(r.base)) ||
                !FullName(r.base).starts_with("minecraft:") || !std::isfinite(r.hardness) ||
                !std::isfinite(r.blastResistance) || !ValidDrops(r.drops) || r.hardness < -1 ||
                r.blastResistance < -1 || r.light < -1 || r.light > 15)
                return Fail(Status::BadArguments);
            if (!content.MayRegister("block", r.id, c.plugin))
                return Fail(Status::Denied);
            auto properties = std::make_shared<ModItemProperties>();
            properties->base = FullName(r.base);
            properties->hardness = r.hardness;
            properties->resistance = r.blastResistance;
            properties->light = r.light;
            CatalogItem item;
            item.name = r.id;
            item.maxStack = 64;
            item.custom = properties;
            if (!catalog.RegisterContent(std::move(item)))
                return Fail(Status::BadArguments);
            SetDrops("blocks/", r.id, r.drops);
            content.Register({"block", r.id, c.plugin,
                              "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) + "}"});
            return {};
        });
        ops.Handle<Op::ContentBiomeRegister>([&](PluginCall& c, const abi::ContentBiome& r) -> Result<void> {
            ContentRegistry::Biome b;
            b.def = r;
            b.base = ContentRegistry::BiomeIndex(r.base);
            for (const std::string& n : r.replaces)
                if (const int i = ContentRegistry::BiomeIndex(n); i >= 0)
                    b.replaces.push_back(i);
            if (!worldapi::ContentId(r.id) || b.base < 0 || b.replaces.empty() || !std::isfinite(r.share) ||
                r.share < 0 || r.share > 1)
                return Fail(Status::BadArguments);
            if (!r.surface.empty())
                b.surface = BlockCatalog::Instance().DefaultBlock(FullName(r.surface));
            if (!r.filler.empty())
                b.filler = BlockCatalog::Instance().DefaultBlock(FullName(r.filler));
            if (!content.MayRegister("biome", r.id, c.plugin))
                return Fail(Status::Denied);
            content.Put(b);
            content.Register({"biome", r.id, c.plugin,
                              "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) +
                                  ",\"grass\":" + std::to_string(r.grassColor) +
                                  ",\"foliage\":" + std::to_string(r.foliageColor) + ",\"water\":" +
                                  std::to_string(r.waterColor) + ",\"fog\":" + std::to_string(r.fogColor) +
                                  ",\"sky\":" + std::to_string(r.skyColor) + "}"});
            return {};
        });
        ops.Handle<Op::ContentDimensionRegister>(
            [&](PluginCall& c, const abi::ContentDimension& r) -> Result<abi::Dimension> {
                auto& catalog = BlockCatalog::Instance();
                if (catalog.ContentLocked() || dimensions.Loaded(kCustom))
                    return Fail(Status::Denied);
                if (!worldapi::ContentId(r.id) || r.layers.size() > kHeight)
                    return Fail(Status::BadArguments);
                ServerConfig terrain;
                terrain.flatLayers.clear();
                uint32_t total = 0;
                for (const auto& layer : r.layers) {
                    if (layer.height == 0 || layer.height > kHeight - total ||
                        !catalog.Knows(FullName(layer.block)))
                        return Fail(Status::BadArguments);
                    terrain.flatLayers.push_back({FullName(layer.block), static_cast<int>(layer.height)});
                    total += layer.height;
                }
                if (content.Find(r.id))
                    return Fail(Status::Denied);
                if (WorldStorage* storage = saver.Storage();
                    storage && !storage->BindCustomDimension(c.plugin + ":" + r.id))
                    return Fail(Status::Denied);
                dimensions.Open(kCustom, std::make_unique<FlatCpuBackend>(terrain));
                content.Register({"dimension", r.id, c.plugin, R"({"dimension":3})"});
                return abi::Dimension::Custom;
            });
        ops.Handle<Op::ChunkFeatureRegister>([&](PluginCall& c, const abi::ChunkFeature& r) -> Result<void> {
            const int dim = static_cast<int>(r.dimension);
            auto& catalog = BlockCatalog::Instance();
            if (!worldapi::ContentId(r.id) || !dimensions.Valid(static_cast<int>(r.dimension)) ||
                r.minY < RangeOf(dim).minY || r.maxY > RangeOf(dim).MaxY() || r.minY > r.maxY ||
                r.attempts == 0 || r.attempts > 64 || !std::isfinite(r.chance) || r.chance < 0 ||
                r.chance > 1 || r.blocks.empty() || r.blocks.size() > 256 ||
                (!r.replace.empty() && !catalog.Knows(FullName(r.replace))))
                return Fail(Status::BadArguments);
            size_t work = r.attempts * r.blocks.size();
            for (const auto& existing : content.Features()) {
                if (existing.definition.id == r.id) {
                    if (existing.owner != c.plugin)
                        return Fail(Status::Denied);
                } else
                    work += existing.definition.attempts * existing.blocks.size();
            }
            if (work > 32768 || content.Features().size() >= 256)
                return Fail(Status::Denied);
            ContentRegistry::Feature feature{c.plugin, r, {}};
            if (!r.replace.empty())
                feature.definition.replace = FullName(r.replace);
            for (const auto& b : r.blocks) {
                const auto& d = b.offset;
                if (d.x < 0 || d.x > 15 || d.z < 0 || d.z > 15 || d.y < RangeOf(dim).minY - r.minY ||
                    d.y > RangeOf(dim).MaxY() - r.maxY || !catalog.Knows(FullName(b.block)))
                    return Fail(Status::BadArguments);
                feature.width = std::max(feature.width, d.x + 1);
                feature.depth = std::max(feature.depth, d.z + 1);
                feature.blocks.push_back(catalog.DefaultBlock(FullName(b.block)));
            }
            content.Put(std::move(feature));
            return {};
        });
        ops.Handle<Op::ContentUnregister>(
            [&](PluginCall& c, const abi::ContentUnregisterRequest& r) -> Result<void> {
                const bool block = r.kind == "block", item = r.kind == "item";
                const abi::ContentEntry* there = content.Find(r.id);
                if ((there && there->kind == r.kind && there->owner != c.plugin) || r.kind == "dimension" ||
                    ((item || block) && BlockCatalog::Instance().ContentLocked()))
                    return Fail(Status::Denied);
                if (!content.Remove(r.kind, r.id))
                    return Fail(Status::NotFound);
                if (block || r.kind == "entity")
                    SetDrops(block ? "blocks/" : "entities/", r.id, {});
                if (item || block)
                    BlockCatalog::Instance().RemoveContent(r.id);
                return {};
            });
        ops.Handle<Op::ContentList>([&](PluginCall&) -> Result<abi::ContentListResponse> {
            abi::ContentListResponse out;
            out.entries = content.Entries();
            return out;
        });
        ops.Handle<Op::ServerContentOwned>([&](PluginCall& c) -> Result<abi::ServerContentOwnedResponse> {
            abi::ServerContentOwnedResponse out;
            for (const auto& e : content.Entries())
                if (e.owner == c.plugin)
                    out.entries.push_back(e);
            return out;
        });
    }
}
