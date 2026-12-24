#include "world/actor/spawn/NaturalSpawner.hpp"

#include "network/session/Session.hpp"
#include "world/actor/BlockShape.hpp"
#include "world/actor/access/Body.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/mob/VanillaEntities.hpp"
#include "world/actor/spawn/Spawner.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/Chunk.hpp"
#include "world/level/levelgen/bedrock/SpawnRules.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace perlin::server::actor {
    namespace {
        using Rules = bedrock::SpawnRules;

        struct Candidate {
            Rules::Context context;
            std::string ground;
            int y = 0;
        };

        constexpr int kBabyChance = 20;

        bool growsUp(const MobDef& def) {
            const auto* vanilla = VanillaEntities::Instance().Get(def.id);
            return vanilla && vanilla->animal.growTicks > 0;
        }

        Rules::Category categoryOf(const std::string& name) {
            return name == "monster" || name == "water_monster" ? Rules::Category::Monster
                   : name == "water_creature"                   ? Rules::Category::Water
                   : name == "ambient"                          ? Rules::Category::Ambient
                                                                : Rules::Category::Creature;
        }

        double nearestPlayer(const Level& level, int x, int y, int z) {
            double nearest = std::numeric_limits<double>::infinity();
            for (const Session* player : level.players()) {
                if (!player->Spectator()) {
                    const double dx = player->X() - x - 0.5, dy = player->Y() - y, dz = player->Z() - z - 0.5;
                    nearest = std::min(nearest, std::sqrt(dx * dx + dy * dy + dz * dz));
                }
            }
            return nearest;
        }

        // What the spawn rules ask about a place; nothing when no mob of this kind fits there.
        std::optional<Candidate> candidateAt(const Level& level, int x, int y, int z, bool aquatic,
                                             bool newLand) {
            const auto* column = level.blocks().Column(x >> 4, z >> 4);
            if (!column || y <= kMinY || y >= kMinY + kHeight - 1) {
                return std::nullopt;
            }
            const auto& blocks = BlockRegistry::Instance();
            const int surface = level.surfaceY(x, z);
            const uint16_t here = level.block(x, y, z), below = level.block(x, y - 1, z);
            const std::string name = blocks.Name(here);
            const bool water = name.ends_with(":water") || name.ends_with(":flowing_water");
            if (aquatic != water ||
                (!water && (BlockSolid(here) || BlockLiquid(here) || !BlockSolid(below)))) {
                return std::nullopt;
            }
            if (!newLand && nearestPlayer(level, x, y, z) < 24) {
                return std::nullopt;
            }
            const bool onSurface = water ? y >= surface - 12 : y >= surface;
            const int light = level.dark(x, y, z) ? 0 : (level.day() ? 15 : 7);
            const int biome = column->BlockNetBiome(x & 15, y, z & 15);
            return Candidate{
                {biome, y, light, level.difficulty(), onSurface, water, {}}, blocks.Name(below), y};
        }

    }

    bool NaturalSpawner::crowded(double x, double y, double z) const {
        const auto& actors = world->ctx().get<Roster>().actors;
        return std::ranges::any_of(actors, [&](entt::entity actor) {
            if (!world->valid(actor) || world->all_of<Dying>(actor)) {
                return false;
            }
            const auto& at = world->get<Position>(actor);
            return std::abs(at.x - x) < 1.0 && std::abs(at.z - z) < 1.0 && std::abs(at.y - y) < 2.0;
        });
    }

    bool NaturalSpawner::fits(const MobDef& def, double x, double y, double z) const {
        return !world->ctx().get<Level>().collides(bodyOf(def, nullptr, false), x, y, z) && !crowded(x, y, z);
    }

    void NaturalSpawner::pack(const std::string& category, const Place& at, bool newLand) const {
        const auto& level = world->ctx().get<Level>();
        auto& random = world->ctx().get<Random>();
        const Rules* rules = level.blocks().Backend().BedrockSpawns();
        if (!rules || rules->Empty()) {
            return;
        }
        const auto group = categoryOf(category);
        const bool aquatic = group == Rules::Category::Water || category == "water_monster";
        const int surface = level.surfaceY(at.x, at.z);
        const auto anyDepth = [&] {
            return kMinY + 2 + random.below(surface - kMinY - 2);
        };
        int y = aquatic ? surface - 2 : newLand ? surface : at.y;
        if (aquatic && surface > kMinY + 8 && random.oneIn(3)) {
            y = anyDepth();
        }
        if (group == Rules::Category::Ambient) {
            // The ambient category includes cave bats, which must not be selected at the surface.
            if (surface <= kMinY + 4) {
                return;
            }
            y = anyDepth();
            while (y > kMinY + 1 && !BlockSolid(level.block(at.x, y - 1, at.z))) {
                --y;
            }
        }
        auto center = candidateAt(level, at.x, y, at.z, aquatic, newLand);
        if (!center) {
            return;
        }
        center->context.ground = center->ground;

        const auto eligible = [&](const Rules::Rule& rule, const Candidate& place) {
            if (rule.category != group || !rule.Matches(place.context)) {
                return false;
            }
            const MobDef* def = FindMob(rule.type.c_str());
            return def && ((def->flags & mobflag::Aquatic) != 0) == aquatic;
        };
        std::vector<const Rules::Rule*> candidates;
        int64_t weight = 0;
        for (const size_t index : rules->Candidates(center->context.biome)) {
            if (const auto& rule = rules->At(index); eligible(rule, *center)) {
                candidates.push_back(&rule);
                weight += rule.weight;
            }
        }
        if (weight <= 0) {
            return;
        }
        int64_t pick = std::uniform_int_distribution<int64_t>(0, weight - 1)(random.engine);
        const auto found = std::ranges::find_if(candidates, [&](const Rules::Rule* rule) {
            return (pick -= rule->weight) < 0;
        });
        const Rules::Rule& chosen = **found;
        const int count = random.pick(chosen.minCount, chosen.maxCount);
        std::vector<std::pair<int, int>> taken;
        for (int i = 0; i < count; ++i) {
            const int x = at.x + random.below(7) - 3;
            const int z = at.z + random.below(7) - 3;
            if (std::ranges::find(taken, std::pair(x, z)) != taken.end()) {
                continue;
            }
            const bool onLand = newLand && group == Rules::Category::Creature && !aquatic;
            auto place =
                candidateAt(level, x, onLand ? level.surfaceY(x, z) : center->y, z, aquatic, newLand);
            if (!place) {
                continue;
            }
            place->context.ground = place->ground;
            // A pack crossing a biome boundary still has to satisfy that biome's tag filter.
            const auto local = rules->Candidates(place->context.biome);
            const bool sameRule = std::ranges::any_of(local, [&](size_t index) {
                return &rules->At(index) == &chosen;
            });
            if (!sameRule || !eligible(chosen, *place)) {
                continue;
            }
            const MobDef* def = FindMob(chosen.type.c_str());
            if (!def || !fits(*def, x + 0.5, place->y, z + 0.5)) {
                continue;
            }
            taken.emplace_back(x, z);
            const bool animal = group == Rules::Category::Creature;
            const auto mob = Spawner(*world).mob(chosen.type, x + 0.5, place->y, z + 0.5, animal);
            if (mob && animal && growsUp(*def) && random.oneIn(kBabyChance)) {
                mob.emplace<Baby>();
            }
        }
    }

    void NaturalSpawner::populate(int chunkX, int chunkZ) const {
        const uint64_t key =
            (static_cast<uint64_t>(static_cast<uint32_t>(chunkX)) << 32) | static_cast<uint32_t>(chunkZ);
        auto& random = world->ctx().get<Random>();
        if (!world->ctx().get<SpawnClock>().populatedChunks.insert(key).second ||
            !world->ctx().get<Level>().rule("domobspawning") || random.between(0, 1) >= 0.1) {
            return;
        }
        const int x = chunkX * 16 + random.below(16);
        const int z = chunkZ * 16 + random.below(16);
        pack("creature", {x, 0, z}, true);
    }

    NaturalSpawner::Census NaturalSpawner::census() const {
        const auto& level = world->ctx().get<Level>();
        Census out;
        eachOf(*world, world->ctx().get<Roster>().actors, [&](entt::entity actor) {
            const auto& at = world->get<Position>(actor);
            if (world->any_of<Dying, Projectile, FishingHook>(actor) || !level.loaded(at.x, at.z)) {
                return;
            }
            const uint32_t flags = world->get<Definition>(actor).def->flags;
            ++(flags & mobflag::Hostile   ? out.monsters
               : flags & mobflag::Aquatic ? out.fish
               : flags & mobflag::Fly     ? out.flyers
                                          : out.animals);
        });
        return out;
    }

    void NaturalSpawner::spawnAroundPlayers() const {
        const auto& level = world->ctx().get<Level>();
        const auto players = level.players();
        if (!level.rule("domobspawning") || players.empty()) {
            return;
        }
        const auto counted = census();
        for (const Session* player : players) {
            if (!player->Spectator()) {
                spawnAround(*player, counted, static_cast<int>(players.size()));
            }
        }
    }

    void NaturalSpawner::spawnMonsters(int x, int z, int surface) const {
        const auto& level = world->ctx().get<Level>();
        auto& random = world->ctx().get<Random>();
        int y = surface;
        if (random.oneIn(3)) {
            y = kMinY + 8 + random.below(std::max(1, surface - kMinY - 8));
            while (y > kMinY + 1 && !BlockSolid(level.block(x, y - 1, z))) {
                --y;
            }
            if (BlockSolid(level.block(x, y, z)) || BlockSolid(level.block(x, y + 1, z))) {
                y = surface;
            }
        }
        if (level.dark(x, y, z) && !BlockLiquid(level.block(x, y - 1, z))) {
            pack("monster", {x, y, z}, false);
        }
    }

    void NaturalSpawner::spawnAround(const Session& player, const Census& census, int players) const {
        const auto& level = world->ctx().get<Level>();
        auto& random = world->ctx().get<Random>();
        const double angle = random.between(0, 2 * std::numbers::pi);
        const double distance = 24 + random.below(80);
        const auto at =
            blockAt(player.X() + std::cos(angle) * distance, 0, player.Z() + std::sin(angle) * distance);
        const int surface = level.surfaceY(at.x, at.z);
        if (surface <= kMinY) {
            return;
        }
        const bool byRules = level.blocks().Backend().BedrockSpawns() != nullptr;
        const bool monsters = level.difficulty() > 0 && census.monsters < 40 * players;
        if (monsters) {
            spawnMonsters(at.x, at.z, surface);
        }
        if (census.fish < 5 * players && random.oneIn(4)) {
            pack("water_creature", {at.x, surface, at.z}, false);
        }
        if (byRules && monsters && random.oneIn(8)) {
            pack("water_monster", {at.x, surface - 2, at.z}, false);
        }
        if (byRules && census.animals < 10 * players && random.oneIn(8)) {
            pack("creature", {at.x, surface, at.z}, false);
        }
        if (census.flyers < 8 * players && random.oneIn(8) && (!level.day() || byRules)) {
            pack("ambient", {at.x, surface, at.z}, false);
        }
    }
}
