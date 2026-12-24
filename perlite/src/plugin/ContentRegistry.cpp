#include "plugin/ContentRegistry.hpp"

#include "network/session/Session.hpp"
#include "server/Config.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "util/JsonText.hpp"
#include "world/actor/component/Definition.hpp"
#include "world/actor/component/Position.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/GeneratorBiomes.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server {
    namespace {
        constexpr int kTopY = kMinY + kHeight - 1;
        constexpr size_t kMostEntries = 4096;

        std::string Quote(const std::string& text) {
            return "\"" + perlin::json::Escape(text) + "\"";
        }
    }

    ContentRegistry::ContentRegistry(const ServerConfig& config, const Dimensions& dimensions,
                                     const PlayerList& players, ActorWorlds& actors)
        : config(config), dimensions(dimensions), players(players), actors(actors) {}

    int ContentRegistry::BiomeIndex(const std::string& name) {
        return GeneratorBiomeIndex(name.starts_with("minecraft:") ? name.substr(10) : name);
    }

    const abi::ContentEntry* ContentRegistry::Find(const std::string& id) const {
        const auto it = std::ranges::find(entries, id, &abi::ContentEntry::id);
        return it == entries.end() ? nullptr : &*it;
    }

    bool ContentRegistry::MayRegister(const std::string& kind, const std::string& id,
                                      const std::string& owner) const {
        const abi::ContentEntry* there = Find(id);
        return entries.size() < kMostEntries && (!there || (there->owner == owner && there->kind == kind));
    }

    void ContentRegistry::Register(abi::ContentEntry entry) {
        std::erase_if(entries, [&](const abi::ContentEntry& e) {
            return e.kind == entry.kind && e.id == entry.id;
        });
        entries.push_back(std::move(entry));
        Announce();
    }

    void ContentRegistry::Put(abi::ContentEntity entity) {
        std::erase_if(entities, [&](const abi::ContentEntity& e) {
            return e.id == entity.id;
        });
        entities.push_back(std::move(entity));
    }

    void ContentRegistry::Put(Biome biome) {
        std::erase_if(biomes, [&](const Biome& b) {
            return b.def.id == biome.def.id;
        });
        biomes.push_back(std::move(biome));
    }

    void ContentRegistry::Put(Feature feature) {
        std::erase_if(features, [&](const Feature& f) {
            return f.definition.id == feature.definition.id;
        });
        features.push_back(std::move(feature));
    }

    bool ContentRegistry::Remove(const std::string& kind, const std::string& id) {
        const auto removed = std::erase_if(entries, [&](const abi::ContentEntry& e) {
            return e.kind == kind && e.id == id;
        });
        if (removed == 0)
            return false;
        if (kind == "biome")
            std::erase_if(biomes, [&](const Biome& b) {
                return b.def.id == id;
            });
        if (kind == "entity")
            std::erase_if(entities, [&](const abi::ContentEntity& e) {
                return e.id == id;
            });
        Announce();
        return true;
    }

    void ContentRegistry::Announce() const {
        std::string list = "[";
        for (size_t i = 0; i < entries.size(); i++) {
            const abi::ContentEntry& e = entries[i];
            list += (i ? "," : "") + std::string("{\"kind\":") + Quote(e.kind) + ",\"id\":" + Quote(e.id) +
                    ",\"owner\":" + Quote(e.owner) + ",\"def\":" + e.json + "}";
        }
        list += "]";
        for (Session* s : players.InGame())
            if (s->contentClient)
                s->SendModChannel("perlin:content", list);
    }

    void ContentRegistry::OnNewChunk(int dimension, ChunkPos pos, ChunkColumn& column) const {
        if (dimension == kOverworld && !biomes.empty()) {
            // Each content biome takes patches (64 blocks across) of the biomes it replaces.
            for (int lx = 0; lx < 16; lx++)
                for (int lz = 0; lz < 16; lz++) {
                    const int wx = pos.x * 16 + lx, wz = pos.z * 16 + lz;
                    const int here = column.GenBiome(lx, lz);
                    for (const Biome& b : biomes) {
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
        for (const auto& f : features) {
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
                    if (!r.replace.empty() &&
                        BlockRegistry::Instance().Name(column.Get(x + d.x, y + d.y, z + d.z)) != r.replace)
                        continue;
                    column.Set(x + d.x, y + d.y, z + d.z, f.blocks[j]);
                }
            }
        }
    }

    void ContentRegistry::TickSpawns() {
        if (entities.empty() || ++ticks % 200 != 0)
            return;
        // Every ten seconds each content entity's spawn rules try a group near each player.
        for (int d = 0; d < kDimensionCount; d++)
            for (Session* p : players.In(d))
                for (const abi::ContentEntity& e : entities)
                    for (const abi::ContentSpawn& rule : e.spawns) {
                        if (static_cast<int>(rule.dimension) != d || rng() % 100 >= rule.weight)
                            continue;
                        int nearby = 0;
                        for (const auto [actor, definition, at] :
                             actors.In(d)
                                 .World()
                                 .view<const actor::Definition, const actor::Position>()
                                 .each())
                            nearby +=
                                e.id == definition.def->id && std::hypot(at.x - p->X(), at.z - p->Z()) < 64;
                        if (nearby >= 8)
                            continue;
                        const double a = static_cast<double>(rng() % 6283) / 1000.0, r = 24 + rng() % 24;
                        const int x = static_cast<int>(p->X() + std::cos(a) * r),
                                  z = static_cast<int>(p->Z() + std::sin(a) * r);
                        ChunkManager* world = dimensions.Loaded(d);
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
                        const int count =
                            static_cast<int>(rule.minGroup + rng() % (std::max(rule.maxGroup, rule.minGroup) -
                                                                      rule.minGroup + 1));
                        for (int i = 0; i < count; i++)
                            actors.In(d).Spawn().mob(e.id, x + 0.5 + i % 2, y + 1, z + 0.5 + i / 2, false);
                    }
    }
}
