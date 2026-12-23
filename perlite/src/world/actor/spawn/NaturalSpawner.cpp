#include "world/actor/ActorInternal.hpp"
#include "world/level/levelgen/bedrock/SpawnRules.hpp"
#include <limits>
#include <optional>

namespace perlin::server {
    void ActorManager::SpawnPack(const std::string& category, int x, int z, int surfaceY, bool chunkGen) {
        if (World().Backend().BedrockSpawns()) {
            SpawnBedrockPack(category, x, z, surfaceY, chunkGen);
            return;
        }
        const auto entry = World().Peek({x >> 4, z >> 4});
        if (!entry)
            return;
        const json::Value* table = World().Backend().Spawns(entry->column.GenBiome(x & 15, z & 15));
        if (!table)
            return;
        const json::Value& list = (*table)[category];
        if (!list.IsArray() || list.items.empty())
            return;
        int64_t total = 0;
        for (const auto& e : list.items)
            total += e["weight"].Int(1);
        if (total <= 0)
            return;
        int64_t pick = static_cast<int64_t>(rng() % static_cast<uint64_t>(total));
        const json::Value* chosen = nullptr;
        for (const auto& e : list.items) {
            pick -= e["weight"].Int(1);
            if (pick < 0) {
                chosen = &e;
                break;
            }
        }
        if (!chosen)
            return;
        const std::string type = (*chosen)["type"].text;
        const MobDef* def = FindMob(type.c_str());
        if (!def)
            return;
        int count = 1;
        const json::Value& c = (*chosen)["count"];
        if (c.kind == json::Value::Kind::Number)
            count = static_cast<int>(c.Int());
        else if (c.IsObject())
            count = static_cast<int>(
                c["min_inclusive"].Int(1) +
                static_cast<int64_t>(
                    rng() % static_cast<unsigned>(std::max<int64_t>(1, c["max_inclusive"].Int(1) -
                                                                           c["min_inclusive"].Int(1) + 1))));
        count = std::clamp(count, 1, 8);
        const bool water = (def->flags & mobflag::Aquatic) != 0;
        std::vector<std::pair<int, int>> taken;
        for (int i = 0; i < count; i++) {
            const int px = x + static_cast<int>(rng() % 7) - 3, pz = z + static_cast<int>(rng() % 7) - 3;
            // One mob to a block: a pack spreads out instead of piling into the same spot.
            if (std::find(taken.begin(), taken.end(), std::make_pair(px, pz)) != taken.end())
                continue;
            const int y = chunkGen ? SurfaceY(px, pz) : surfaceY;
            if (y <= kMinY)
                continue;
            const uint16_t ground = World().GetBlock(px, y - 1, pz);
            if (water != BlockLiquid(ground) && !water)
                continue;
            if (water && !BlockLiquid(ground))
                continue;
            const double sy = water ? y - 2.0 : y;
            Mob probe;
            probe.def = def;
            if (Collides(probe, px + 0.5, sy, pz + 0.5))
                continue;
            if (!water && category == "creature") {
                const std::string g = BlockRegistry::Instance().Name(ground);
                if (!g.contains("grass_block") && !g.contains("snow") && !g.contains("sand") &&
                    !g.contains("podzol") && !g.contains("mycelium") && !g.contains("dirt") &&
                    !g.contains("moss"))
                    continue;
            }
            bool crowded = false;
            for (const Mob& other : mobs)
                if (!other.deathTime && std::abs(other.x - (px + 0.5)) < 1.0 &&
                    std::abs(other.z - (pz + 0.5)) < 1.0 && std::abs(other.y - sy) < 2.0) {
                    crowded = true;
                    break;
                }
            if (crowded)
                continue;
            taken.emplace_back(px, pz);
            Mob* m = Spawn(def->id, px + 0.5, sy, pz + 0.5, category == "creature");
            const std::string_view id = def->id;
            const bool ageable = (VanillaEntities::Instance().Get(def->id) &&
                                  VanillaEntities::Instance().Get(def->id)->animal.growTicks > 0) ||
                                 id == "minecraft:cow" || id == "minecraft:chicken" ||
                                 id == "minecraft:sheep" || id == "minecraft:pig" ||
                                 id == "minecraft:mooshroom" || id == "minecraft:goat" ||
                                 id == "minecraft:rabbit" || id == "minecraft:wolf" || id == "minecraft:cat";
            if (m && ageable && (def->flags & mobflag::Hostile) == 0 && rng() % 20 == 0)
                m->baby = true;
        }
    }

    void ActorManager::SpawnBedrockPack(const std::string& category, int x, int z, int candidateY,
                                        bool chunkGen) {
        using Rules = bedrock::SpawnRules;
        const Rules* rules = World().Backend().BedrockSpawns();
        if (!rules || rules->Empty())
            return;
        const bool aquaticMonster = category == "water_monster";
        const auto group = category == "monster" || aquaticMonster ? Rules::Category::Monster
                           : category == "water_creature"          ? Rules::Category::Water
                           : category == "ambient"                 ? Rules::Category::Ambient
                                                                   : Rules::Category::Creature;
        const bool aquatic = group == Rules::Category::Water || aquaticMonster;
        const auto players = server.PlayersIn(dimension);
        // The server currently has no light engine: keep the existing conservative sky/night test.
        // A future authoritative light query can replace this without changing the rule compiler.
        struct Candidate {
            Rules::Context context;
            std::string ground;
            int y;
        };
        const auto at = [&](int px, int pz, int requestedY) -> std::optional<Candidate> {
            const auto entry = World().Peek({px >> 4, pz >> 4});
            if (!entry)
                return std::nullopt;
            const int surface = SurfaceY(px, pz);
            int y = requestedY;
            if (y <= kMinY || y >= kMinY + kHeight - 1)
                return std::nullopt;
            const auto& column = entry->column;
            const uint16_t b = World().GetBlock(px, y, pz);
            const bool water = BlockRegistry::Instance().Name(b).ends_with(":water") ||
                               BlockRegistry::Instance().Name(b).ends_with(":flowing_water");
            if (aquatic != water || (!water && (BlockSolid(b) || BlockLiquid(b))))
                return std::nullopt;
            const uint16_t below = World().GetBlock(px, y - 1, pz);
            if (!water && !BlockSolid(below))
                return std::nullopt;
            double distance = std::numeric_limits<double>::infinity();
            for (Session* player : players)
                if (!player->Spectator()) {
                    const double dx = player->X() - px - 0.5, dy = player->Y() - y,
                                 dz = player->Z() - pz - 0.5;
                    distance = std::min(distance, std::sqrt(dx * dx + dy * dy + dz * dz));
                }
            if (!std::isfinite(distance))
                distance = chunkGen ? 24 : 1e9;
            if (!chunkGen && distance < 24)
                return std::nullopt;
            const bool isSurface = water ? y >= surface - 12 : y >= surface;
            const int light = Dark(px, y, pz) ? 0 : (Day() ? 15 : 7);
            const int biome = column.BlockNetBiome(px & 15, y, pz & 15);
            Candidate out{{biome, y, light, server.Config().difficulty, isSurface, water, distance, {}},
                          BlockRegistry::Instance().Name(below),
                          y};
            return out;
        };
        const int surface = SurfaceY(x, z);
        if (aquatic)
            candidateY = surface - 2;
        else if (chunkGen)
            candidateY = surface;
        if (aquatic && surface > kMinY + 8 && rng() % 3 == 0)
            candidateY = kMinY + 2 + static_cast<int>(rng() % static_cast<unsigned>(surface - kMinY - 2));
        if (group == Rules::Category::Ambient) {
            // The ambient category includes cave bats, which must not be selected at the surface.
            if (surface <= kMinY + 4)
                return;
            candidateY = kMinY + 2 + static_cast<int>(rng() % static_cast<unsigned>(surface - kMinY - 2));
            while (candidateY > kMinY + 1 && !BlockSolid(World().GetBlock(x, candidateY - 1, z)))
                --candidateY;
        }
        auto center = at(x, z, candidateY);
        if (!center)
            return;
        center->context.ground = center->ground;
        const auto eligible = [&](const Rules::Rule& r, const Candidate& c) {
            if (r.category != group || !r.Matches(c.context))
                return false;
            const MobDef* def = FindMob(r.type.c_str());
            if (!def || ((def->flags & mobflag::Aquatic) != 0) != aquatic)
                return false;
            // These have special hard-coded spawn requirements in BDS, not encoded by the JSON rule.
            // Avoid unrestricted spawning until those engines are available.
            if (r.type == "minecraft:phantom" || r.type == "minecraft:guardian" ||
                r.type == "minecraft:slime" || r.type == "minecraft:zombie_horse")
                return false;
            const int limit = c.context.surface ? r.surfaceLimit : r.undergroundLimit;
            if (limit >= 0) {
                int nearby = 0;
                for (const Mob& m : mobs)
                    if (!m.deathTime && m.def && r.type == m.def->id && std::abs(m.x - x) <= 32 &&
                        std::abs(m.z - z) <= 32 && std::abs(m.y - c.y) <= 32)
                        ++nearby;
                if (nearby >= limit)
                    return false;
            }
            return true;
        };
        std::vector<const Rules::Rule*> candidates;
        int64_t weight = 0;
        for (size_t index : rules->Candidates(center->context.biome)) {
            const auto& r = rules->At(index);
            if (eligible(r, *center)) {
                candidates.push_back(&r);
                weight += r.weight;
            }
        }
        if (weight <= 0)
            return;
        int64_t pick = std::uniform_int_distribution<int64_t>(0, weight - 1)(rng);
        const Rules::Rule* chosen = nullptr;
        for (const auto* r : candidates)
            if ((pick -= r->weight) < 0) {
                chosen = r;
                break;
            }
        if (!chosen)
            return;
        const int count = std::uniform_int_distribution<int>(chosen->minCount, chosen->maxCount)(rng);
        std::vector<std::pair<int, int>> taken;
        for (int i = 0; i < count; ++i) {
            const int px = x + static_cast<int>(rng() % 7) - 3, pz = z + static_cast<int>(rng() % 7) - 3;
            if (std::find(taken.begin(), taken.end(), std::make_pair(px, pz)) != taken.end())
                continue;
            const int y =
                chunkGen && group == Rules::Category::Creature && !aquatic ? SurfaceY(px, pz) : center->y;
            auto c = at(px, pz, y);
            if (!c)
                continue;
            c->context.ground = c->ground;
            // A pack crossing a biome boundary still has to satisfy that biome's tag filter.
            bool validBiome = false;
            for (size_t index : rules->Candidates(c->context.biome))
                if (&rules->At(index) == chosen) {
                    validBiome = true;
                    break;
                }
            if (!validBiome || !eligible(*chosen, *c))
                continue;
            const std::string type = chosen->ChooseType(rng);
            const MobDef* def = FindMob(type.c_str());
            if (!def)
                continue;
            Mob probe;
            probe.def = def;
            if (Collides(probe, px + 0.5, c->y, pz + 0.5))
                continue;
            bool crowded = false;
            for (const Mob& m : mobs)
                if (!m.deathTime && std::abs(m.x - px - 0.5) < 1.0 && std::abs(m.z - pz - 0.5) < 1.0 &&
                    std::abs(m.y - c->y) < 2.0) {
                    crowded = true;
                    break;
                }
            if (crowded)
                continue;
            taken.emplace_back(px, pz);
            Mob* m = Spawn(type, px + 0.5, c->y, pz + 0.5, group == Rules::Category::Creature);
            if (m &&
                ((def->flags & mobflag::BabyOk) ||
                 (group == Rules::Category::Creature && VanillaEntities::Instance().Get(def->id) &&
                  VanillaEntities::Instance().Get(def->id)->animal.growTicks > 0)) &&
                rng() % 20 == 0) {
                m->baby = true;
                NotifyAnimal(*m);
            }
        }
    }

    void ActorManager::OnChunkReady(int chunkX, int chunkZ) {
        const uint64_t key =
            (static_cast<uint64_t>(static_cast<uint32_t>(chunkX)) << 32) | static_cast<uint32_t>(chunkZ);
        if (!spawnedChunks.insert(key).second)
            return;
        if (!server.RuleValue("domobspawning"))
            return;
        if (std::uniform_real_distribution<double>(0, 1)(rng) >= 0.1)
            return;
        const int x = chunkX * 16 + static_cast<int>(rng() % 16),
                  z = chunkZ * 16 + static_cast<int>(rng() % 16);
        SpawnPack("creature", x, z, 0, true);
    }

    void ActorManager::NaturalSpawns() {
        if (!server.RuleValue("domobspawning"))
            return;
        const std::vector<Session*> players = server.PlayersIn(dimension);
        if (players.empty())
            return;
        int monsters = 0, water = 0, ambient = 0, creatures = 0;
        for (const Mob& m : mobs) {
            if (m.deathTime || m.projectile ||
                !World().Peek(
                    {static_cast<int>(std::floor(m.x)) >> 4, static_cast<int>(std::floor(m.z)) >> 4}))
                continue;
            if (m.def->flags & mobflag::Hostile)
                monsters++;
            else if (m.def->flags & mobflag::Aquatic)
                water++;
            else if (m.def->flags & mobflag::Fly)
                ambient++;
            else
                creatures++;
        }
        const size_t n = players.size();
        for (Session* s : players) {
            if (s->Spectator())
                continue;
            const double a = std::uniform_real_distribution<double>(0, 2 * kPi)(rng);
            const double r = 24 + static_cast<double>(rng() % 80);
            const int x = static_cast<int>(std::floor(s->X() + std::cos(a) * r));
            const int z = static_cast<int>(std::floor(s->Z() + std::sin(a) * r));
            if (!World().Peek({x >> 4, z >> 4}))
                continue;
            const int surface = SurfaceY(x, z);
            if (surface <= kMinY)
                continue;
            if (server.Config().difficulty > 0 && monsters < static_cast<int>(40 * n)) {
                int y = surface;
                if (rng() % 3 == 0) {
                    y = kMinY + 8 +
                        static_cast<int>(rng() % static_cast<unsigned>(std::max(1, surface - kMinY - 8)));
                    while (y > kMinY + 1 && !BlockSolid(World().GetBlock(x, y - 1, z)))
                        y--;
                    if (BlockSolid(World().GetBlock(x, y, z)) || BlockSolid(World().GetBlock(x, y + 1, z)))
                        y = surface;
                }
                if (Dark(x, y, z) && !BlockLiquid(World().GetBlock(x, y - 1, z)))
                    SpawnPack("monster", x, z, y, false);
            }
            if (water < static_cast<int>(5 * n) && rng() % 4 == 0)
                SpawnPack("water_creature", x, z, surface, !World().Backend().BedrockSpawns());
            if (World().Backend().BedrockSpawns() && server.Config().difficulty > 0 &&
                monsters < static_cast<int>(40 * n) && rng() % 8 == 0)
                SpawnBedrockPack("water_monster", x, z, surface - 2, false);
            if (World().Backend().BedrockSpawns() && creatures < static_cast<int>(10 * n) && rng() % 8 == 0)
                SpawnPack("creature", x, z, surface, false);
            if (ambient < static_cast<int>(8 * n) && rng() % 8 == 0 &&
                (!Day() || World().Backend().BedrockSpawns()))
                SpawnPack("ambient", x, z, surface, !World().Backend().BedrockSpawns());
        }
    }
}
