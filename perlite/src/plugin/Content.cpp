// Content mods (Perlin API revision 3): entities, items, blocks and biomes registered by server mods,
// simulated on their vanilla bases, announced to the client mods that draw them over the mod channel.
#include "server/Server.hpp"
#include "plugin/WorldApiPolicy.hpp"
#if PERLIN_API_REVISION >= 8
#include <perlin/peer_api.hpp>
#endif

#include "world/actor/ActorManager.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/ChunkManager.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/loot/Loot.hpp"
#include "world/inventory/Inventory.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace perlin::server {
    namespace {
        using abi::Status;
        template <class T> using Result = abi::host::Result<T>;
        std::unexpected<Status> Fail(Status s) {
            return std::unexpected(s);
        }
        std::string FullName(const std::string& n) {
            return !n.contains(':') ? "minecraft:" + n : n;
        }
        constexpr int kTopY = kMinY + kHeight - 1;
    }

    struct Server::ContentState {
        struct Biome {
            abi::ContentBiome def;
            int base = -1;
            std::vector<int> replaces;
            uint16_t surface = 0, filler = 0;
        };
        std::vector<abi::ContentEntry> entries;
        std::vector<abi::ContentEntity> entities;
        std::vector<Biome> biomes;
#if PERLIN_API_REVISION >= 10
        struct Feature {
            std::string owner;
            abi::ChunkFeature definition;
            std::vector<uint16_t> blocks;
            int width = 1, depth = 1;
        };
        std::vector<Feature> features;
#endif
        int ticks = 0;
    };

    namespace {
        std::string Bare(std::string_view s) {
            if (s.starts_with("minecraft:"))
                s.remove_prefix(10);
            return std::string(s);
        }
        bool ContentId(const std::string& id) {
            return worldapi::ContentId(id);
        }
        std::string Quote(const std::string& s) {
            std::string out = "\"";
            for (const char c : s) {
                if (c == '"' || c == '\\')
                    out += '\\';
                if (static_cast<unsigned char>(c) >= 0x20)
                    out += c;
            }
            return out + "\"";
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
        int BiomeIndex(const std::string& name) {
            const std::string bare = Bare(name);
            for (int i = 0; i < vanilla::kBiomeCount; i++)
                if (bare == vanilla::kBiomes[i].java)
                    return i;
            return -1;
        }
    }

    void Server::EnsureContent() {
        if (!content)
            content = std::make_shared<ContentState>();
    }

    Result<void> Server::OpContentEntityRegister(PluginCall& c, const abi::ContentEntity& r) {
        EnsureContent();
        if (!ContentId(r.id))
            return Fail(Status::BadArguments);
        if (content->entries.size() >= 4096 || std::ranges::any_of(content->entries, [&](const auto& e) {
                return e.id == r.id && (e.owner != c.plugin || e.kind != "entity");
            }))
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
        {
            std::string error;
            LootTables::Instance().Override("entities/" + r.id, r.drops.empty() ? "" : DropsJson(r.drops),
                                            error);
        }
        std::erase_if(content->entities, [&](const abi::ContentEntity& e) {
            return e.id == r.id;
        });
        content->entities.push_back(r);
        std::erase_if(content->entries, [&](const abi::ContentEntry& e) {
            return e.kind == "entity" && e.id == r.id;
        });
        content->entries.push_back({"entity", r.id, c.plugin,
                                    "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) +
                                        ",\"health\":" + std::to_string(t->def.health) +
                                        ",\"width\":" + std::to_string(t->def.width) +
                                        ",\"height\":" + std::to_string(t->def.height) + "}"});
        AnnounceContent();
        return {};
    }

    Result<void> Server::OpContentItemRegister(PluginCall& c, const abi::ContentItem& r) {
        EnsureContent();
        auto& catalog = BlockCatalog::Instance();
        if (catalog.ContentLocked())
            return Fail(Status::Denied);
        const auto* base = catalog.ItemByName(FullName(r.base));
        if (!ContentId(r.id) || !base || base->custom || r.maxStack > 255 || r.durability > 32767 ||
            r.displayName.size() > 512 || r.icon.size() > 256 || !std::isfinite(r.attack) || r.attack < 0 ||
            r.attack > 100000 || r.food < 0 || r.food > 20 || !std::isfinite(r.saturation) ||
            r.saturation < 0 || r.saturation > 20)
            return Fail(Status::BadArguments);
        if (content->entries.size() >= 4096 || std::ranges::any_of(content->entries, [&](const auto& e) {
                return e.id == r.id && (e.owner != c.plugin || e.kind != "item");
            }))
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
        item.maxDurability = r.durability ? static_cast<int>(r.durability) : MaxDurability(base->networkId);
        item.custom = properties;
        if (!catalog.RegisterContent(std::move(item)))
            return Fail(Status::BadArguments);
        std::erase_if(content->entries, [&](const abi::ContentEntry& e) {
            return e.kind == "item" && e.id == r.id;
        });
        content->entries.push_back({"item", r.id, c.plugin,
                                    "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) +
                                        ",\"name\":" + Quote(r.displayName) + ",\"icon\":" + Quote(r.icon) +
                                        "}"});
        AnnounceContent();
        return {};
    }

    Result<void> Server::OpContentBlockRegister(PluginCall& c, const abi::ContentBlock& r) {
        EnsureContent();
        auto& catalog = BlockCatalog::Instance();
        if (catalog.ContentLocked())
            return Fail(Status::Denied);
        if (!ContentId(r.id) || !catalog.Knows(FullName(r.base)) ||
            !FullName(r.base).starts_with("minecraft:") || !std::isfinite(r.hardness) ||
            !std::isfinite(r.blastResistance) || !ValidDrops(r.drops) || r.hardness < -1 ||
            r.blastResistance < -1 || r.light < -1 || r.light > 15)
            return Fail(Status::BadArguments);
        if (content->entries.size() >= 4096 || std::ranges::any_of(content->entries, [&](const auto& e) {
                return e.id == r.id && (e.owner != c.plugin || e.kind != "block");
            }))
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
        {
            std::string error;
            LootTables::Instance().Override("blocks/" + r.id, r.drops.empty() ? "" : DropsJson(r.drops),
                                            error);
        }
        std::erase_if(content->entries, [&](const abi::ContentEntry& e) {
            return e.kind == "block" && e.id == r.id;
        });
        content->entries.push_back({"block", r.id, c.plugin,
                                    "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) + "}"});
        AnnounceContent();
        return {};
    }

    Result<void> Server::OpContentBiomeRegister(PluginCall& c, const abi::ContentBiome& r) {
        EnsureContent();
        ContentState::Biome b;
        b.def = r;
        b.base = BiomeIndex(r.base);
        for (const std::string& n : r.replaces)
            if (const int i = BiomeIndex(n); i >= 0)
                b.replaces.push_back(i);
        if (!ContentId(r.id) || b.base < 0 || b.replaces.empty() || !std::isfinite(r.share) || r.share < 0 ||
            r.share > 1)
            return Fail(Status::BadArguments);
        if (!r.surface.empty())
            b.surface = BlockCatalog::Instance().DefaultBlock(FullName(r.surface));
        if (!r.filler.empty())
            b.filler = BlockCatalog::Instance().DefaultBlock(FullName(r.filler));
        if (content->entries.size() >= 4096 || std::ranges::any_of(content->entries, [&](const auto& e) {
                return e.id == r.id && (e.owner != c.plugin || e.kind != "biome");
            }))
            return Fail(Status::Denied);
        std::erase_if(content->biomes, [&](const ContentState::Biome& e) {
            return e.def.id == r.id;
        });
        content->biomes.push_back(b);
        std::erase_if(content->entries, [&](const abi::ContentEntry& e) {
            return e.kind == "biome" && e.id == r.id;
        });
        content->entries.push_back(
            {"biome", r.id, c.plugin,
             "{\"id\":" + Quote(r.id) + ",\"base\":" + Quote(FullName(r.base)) + ",\"grass\":" +
                 std::to_string(r.grassColor) + ",\"foliage\":" + std::to_string(r.foliageColor) +
                 ",\"water\":" + std::to_string(r.waterColor) + ",\"fog\":" + std::to_string(r.fogColor) +
                 ",\"sky\":" + std::to_string(r.skyColor) + "}"});
        AnnounceContent();
        return {};
    }

    Result<void> Server::OpContentUnregister(PluginCall& c, const abi::ContentUnregisterRequest& r) {
        EnsureContent();
        if (std::ranges::any_of(content->entries, [&](const auto& e) {
                return e.kind == r.kind && e.id == r.id && e.owner != c.plugin;
            }))
            return Fail(Status::Denied);
        if (r.kind == "dimension" ||
            ((r.kind == "item" || r.kind == "block") && BlockCatalog::Instance().ContentLocked()))
            return Fail(Status::Denied);
        const size_t before = content->entries.size();
        std::erase_if(content->entries, [&](const abi::ContentEntry& e) {
            return e.kind == r.kind && e.id == r.id;
        });
        if (content->entries.size() == before)
            return Fail(Status::NotFound);
        if (r.kind == "block" || r.kind == "entity") {
            std::string error;
            LootTables::Instance().Override((r.kind == "block" ? "blocks/" : "entities/") + r.id, "", error);
        }
        if (r.kind == "item" || r.kind == "block")
            BlockCatalog::Instance().RemoveContent(r.id);
        if (r.kind == "biome")
            std::erase_if(content->biomes, [&](const ContentState::Biome& e) {
                return e.def.id == r.id;
            });
        if (r.kind == "entity")
            std::erase_if(content->entities, [&](const abi::ContentEntity& e) {
                return e.id == r.id;
            });
        AnnounceContent();
        return {};
    }

    Result<abi::ContentListResponse> Server::OpContentList(PluginCall&) {
        EnsureContent();
        abi::ContentListResponse out;
        out.entries = content->entries;
        return out;
    }

#if PERLIN_API_REVISION >= 8
    Result<abi::ServerContentOwnedResponse> Server::OpServerContentOwned(PluginCall& c) {
        EnsureContent();
        abi::ServerContentOwnedResponse out;
        for (const auto& e : content->entries)
            if (e.owner == c.plugin)
                out.entries.push_back(e);
        return out;
    }
    Result<abi::RemoteApiInfo> Server::OpServerClientApiGet(PluginCall&,
                                                            const abi::ServerClientApiGetRequest& r) {
        auto* player = FindSession(r.player);
        if (!player || !player->InGame())
            return Fail(Status::NotFound);
        abi::RemoteApiInfo out;
        out.revision = player->contentClientRevision;
        out.negotiated = out.revision >= 8;
        out.features = ::perlin::peer_api::Features(out.revision);
        return out;
    }
#endif
    Result<void> Server::OpModChannelSend(PluginCall&, const abi::ModChannelMessage& m) {
        if (m.channel.empty() || m.channel.size() > 64 || m.body.size() > 65536 ||
            m.channel.starts_with("perlin:"))
            return Fail(Status::BadArguments);
        const std::string body(m.body.begin(), m.body.end());
        if (m.player == 0) {
            for (int d = 0; d < kDimensionCount; ++d)
                for (Session* s : PlayersIn(d))
                    s->SendModChannel(m.channel, body);
            return {};
        }
        Session* s = FindSession(m.player);
        if (!s)
            return Fail(Status::NotFound);
        s->SendModChannel(m.channel, body);
        return {};
    }

    void Server::AnnounceContent() {
        EnsureContent();
        std::string list = "[";
        for (size_t i = 0; i < content->entries.size(); i++) {
            const abi::ContentEntry& e = content->entries[i];
            list += (i ? "," : "") + std::string("{\"kind\":") + Quote(e.kind) + ",\"id\":" + Quote(e.id) +
                    ",\"owner\":" + Quote(e.owner) + ",\"def\":" + e.json + "}";
        }
        list += "]";
        for (int d = 0; d < kDimensionCount; d++)
            for (Session* s : PlayersIn(d))
                if (s->contentClient)
                    s->SendModChannel("perlin:content", list);
    }

    void Server::HookModChannel(Session& from, const std::string& channel, const std::string& body) {
        if (channel == "perlin:hello") {
            // A client mod for content: it gets the content list now and the type of every content
            // entity it is shown from now on.
            from.contentClient = true;
#if PERLIN_API_REVISION >= 8
            from.contentClientRevision = ::perlin::peer_api::ParseRevision(body);
            if (from.contentClientRevision >= 8)
                from.SendModChannel("perlin:api", std::to_string(abi::kApiRevision));
#endif
            AnnounceContent();
            return;
        }
        if (channel.starts_with("perlin:"))
            return;
        if (plugins->AnyoneListens(abi::Event::ModChannel))
            plugins->Dispatch<abi::Event::ModChannel>(
                {from.Id(), channel, std::vector<uint8_t>(body.begin(), body.end())});
    }

#if PERLIN_API_REVISION >= 10
    Result<abi::Dimension> Server::OpContentDimensionRegister(PluginCall& c, const abi::ContentDimension& r) {
        auto& catalog = BlockCatalog::Instance();
        if (catalog.ContentLocked() || LoadedWorld(kCustom))
            return Fail(Status::Denied);
        if (!ContentId(r.id) || r.layers.size() > kHeight)
            return Fail(Status::BadArguments);
        ServerConfig terrain;
        terrain.flatLayers.clear();
        uint32_t total = 0;
        for (const auto& layer : r.layers) {
            if (layer.height == 0 || layer.height > kHeight - total || !catalog.Knows(FullName(layer.block)))
                return Fail(Status::BadArguments);
            terrain.flatLayers.push_back({FullName(layer.block), static_cast<int>(layer.height)});
            total += layer.height;
        }
        EnsureContent();
        if (std::ranges::any_of(content->entries, [&](const auto& e) {
                return e.id == r.id;
            }))
            return Fail(Status::Denied);
        if (storage && !storage->BindCustomDimension(c.plugin + ":" + r.id))
            return Fail(Status::Denied);
        auto slot = std::make_unique<ChunkManager>(std::make_unique<FlatCpuBackend>(terrain),
                                                   config.maxThreads, kCustom);
        slot->SetStore(storage.get());
        otherWorlds[kCustom] = std::move(slot);
        content->entries.push_back({"dimension", r.id, c.plugin, R"({"dimension":3})"});
        return abi::Dimension::Custom;
    }

    Server::BlockContainer* Server::OwnedMachine(PluginCall& c, const abi::MachinePosition& p) {
        const int dim = static_cast<int>(p.dimension);
        if (!content || dim < 0 || dim >= kDimensionCount || p.x < -30000000 || p.x > 30000000 ||
            p.z < -30000000 || p.z > 30000000 || p.y < RangeOf(dim).minY || p.y > RangeOf(dim).MaxY())
            return nullptr;
        auto* world = LoadedWorld(dim);
        if (!world || !world->Column(p.x >> 4, p.z >> 4))
            return nullptr;
        const auto name = BlockRegistry::Instance().Name(world->GetBlock(p.x, p.y, p.z));
        for (const auto& entry : content->entries)
            if (entry.owner == c.plugin && entry.kind == "block" && entry.id == name)
                return ContainerAt(dim, p.x, p.y, p.z);
        return nullptr;
    }

    Result<void> Server::OpChunkFeatureRegister(PluginCall& c, const abi::ChunkFeature& r) {
        const int dim = static_cast<int>(r.dimension);
        auto& catalog = BlockCatalog::Instance();
        if (!ContentId(r.id) || !ValidDimension(r.dimension) || r.minY < RangeOf(dim).minY ||
            r.maxY > RangeOf(dim).MaxY() || r.minY > r.maxY || r.attempts == 0 || r.attempts > 64 ||
            !std::isfinite(r.chance) || r.chance < 0 || r.chance > 1 || r.blocks.empty() ||
            r.blocks.size() > 256 || (!r.replace.empty() && !catalog.Knows(FullName(r.replace))))
            return Fail(Status::BadArguments);
        EnsureContent();
        size_t work = r.attempts * r.blocks.size();
        for (const auto& existing : content->features) {
            if (existing.definition.id == r.id) {
                if (existing.owner != c.plugin)
                    return Fail(Status::Denied);
            } else
                work += existing.definition.attempts * existing.blocks.size();
        }
        if (work > 32768 || content->features.size() >= 256)
            return Fail(Status::Denied);
        ContentState::Feature feature{c.plugin, r, {}};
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
        std::erase_if(content->features, [&](const auto& f) {
            return f.definition.id == r.id;
        });
        content->features.push_back(std::move(feature));
        return {};
    }
#endif

    void Server::ContentOnNewChunk(int dimension, ChunkPos pos, ChunkColumn& column) {
        if (content && !content->biomes.empty() && dimension == kOverworld) {
            // Each content biome takes patches (64 blocks across) of the biomes it replaces.
            for (int lx = 0; lx < 16; lx++)
                for (int lz = 0; lz < 16; lz++) {
                    const int wx = pos.x * 16 + lx, wz = pos.z * 16 + lz;
                    const int here = column.GenBiome(lx, lz);
                    for (const ContentState::Biome& b : content->biomes) {
                        if (std::ranges::find(b.replaces, here) == b.replaces.end())
                            continue;
                        uint64_t h =
                            static_cast<uint64_t>(config.seed) ^
                            (static_cast<uint64_t>(static_cast<int64_t>(wx >> 6)) * 0x9E3779B97F4A7C15ull) ^
                            (static_cast<uint64_t>(static_cast<int64_t>(wz >> 6)) * 0xC2B2AE3D27D4EB4Full) ^
                            std::hash<std::string>{}(b.def.id);
                        h ^= h >> 29;
                        h *= 0xBF58476D1CE4E5B9ull;
                        h ^= h >> 32;
                        if (static_cast<float>(h % 10000) / 10000.0f >= b.def.share)
                            continue;
                        int y = kTopY;
                        while (y > kMinY && column.Get(lx, y, lz) == BlockRegistry::kAir)
                            y--;
                        if (b.surface && y > kMinY)
                            column.Set(lx, y, lz, b.surface);
                        if (b.filler)
                            for (int k = 1; k <= 3 && y - k > kMinY; k++)
                                column.Set(lx, y - k, lz, b.filler);
                        break;
                    }
                }
        }
#if PERLIN_API_REVISION >= 10
        if (content)
            for (const auto& f : content->features) {
                const auto& r = f.definition;
                if (static_cast<int>(r.dimension) != dimension)
                    continue;
                uint64_t seed = config.seed ^ (uint64_t(uint32_t(pos.x)) << 32) ^ uint32_t(pos.z);
                for (unsigned char ch : r.id)
                    seed = (seed ^ ch) * 1099511628211ULL;
                std::mt19937_64 random(seed);
                for (uint32_t i = 0; i < r.attempts; ++i) {
                    if (static_cast<double>(random() >> 11) * 0x1p-53 >= r.chance)
                        continue;
                    const int x = random() % (17 - f.width);
                    const int z = random() % (17 - f.depth);
                    const int y = r.minY + static_cast<int>(random() % (r.maxY - r.minY + 1));
                    for (size_t j = 0; j < r.blocks.size(); ++j) {
                        const auto& d = r.blocks[j].offset;
                        if (!r.replace.empty() && BlockRegistry::Instance().Name(
                                                      column.Get(x + d.x, y + d.y, z + d.z)) != r.replace)
                            continue;
                        column.Set(x + d.x, y + d.y, z + d.z, f.blocks[j]);
                    }
                }
            }
#endif
        if (plugins->AnyoneListens(abi::Event::ChunkGenerated))
            plugins->Dispatch<abi::Event::ChunkGenerated>(
                {static_cast<abi::Dimension>(dimension), pos.x, pos.z});
    }

    void Server::TickContentSpawns() {
        if (!content || content->entities.empty() || ++content->ticks % 200 != 0)
            return;
        // Every ten seconds each content entity's spawn rules try a group near each player.
        for (int d = 0; d < kDimensionCount; d++)
            for (Session* p : PlayersIn(d))
                for (const abi::ContentEntity& e : content->entities)
                    for (const abi::ContentSpawn& rule : e.spawns) {
                        if (static_cast<int>(rule.dimension) != d || worldRng() % 100 >= rule.weight)
                            continue;
                        int near = 0;
                        for (const Mob& m : MobsIn(d).All())
                            near += m.def && e.id == m.def->id && std::hypot(m.x - p->X(), m.z - p->Z()) < 64;
                        if (near >= 8)
                            continue;
                        const double a = static_cast<double>(worldRng() % 6283) / 1000.0,
                                     r = 24 + worldRng() % 24;
                        const int x = static_cast<int>(p->X() + std::cos(a) * r),
                                  z = static_cast<int>(p->Z() + std::sin(a) * r);
                        ChunkManager* world = LoadedWorld(d);
                        const auto entry = world ? world->Peek({x >> 4, z >> 4}) : nullptr;
                        if (!entry)
                            continue;
                        if (!rule.biomes.empty()) {
                            const int b = entry->column.GenBiome(x & 15, z & 15);
                            bool ok = false;
                            for (const std::string& n : rule.biomes)
                                ok = ok || BiomeIndex(n) == b;
                            if (!ok)
                                continue;
                        }
                        int y = d == kNether ? 120 : kTopY;
                        while (y > kMinY && !BlockSolid(world->GetBlock(x, y, z)))
                            y--;
                        const int count = static_cast<int>(
                            rule.minGroup +
                            worldRng() % (std::max(rule.maxGroup, rule.minGroup) - rule.minGroup + 1));
                        for (int i = 0; i < count; i++)
                            MobsIn(d).Spawn(e.id, x + 0.5 + i % 2, y + 1, z + 0.5 + i / 2, false);
                    }
    }
}
