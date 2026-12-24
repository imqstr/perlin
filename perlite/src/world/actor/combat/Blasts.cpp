#include "world/actor/combat/Blasts.hpp"

#include "network/session/Session.hpp"
#include "world/actor/access/Budget.hpp"
#include "world/actor/access/Grid.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/access/Roster.hpp"
#include "util/ThreadPool.hpp"
#include "world/actor/combat/Combat.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/spawn/Spawner.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace perlin::server::actor {
    namespace {
        constexpr size_t kCoarseBlasts = 512;

        float damageAt(double impact, double reach) {
            return static_cast<float>((impact * impact + impact) / 2.0 * 7.0 * reach + 1.0);
        }
    }

    Blast Blasts::prepare(double x, double y, double z, float power, uint64_t source,
                          bool breakBlocks) const {
        Blast blast{.x = x, .y = y, .z = z, .power = power, .source = source, .breakBlocks = breakBlocks};
        if (const auto origin = world->ctx().get<Roster>().find(source); origin != entt::null) {
            blast.fromTnt = world->all_of<PrimedTnt>(origin);
            if (world->all_of<Creature>(origin)) {
                blast.sourceType = world->get<Definition>(origin).def->id;
            }
        }
        blast.seed = static_cast<uint32_t>(world->ctx().get<Random>().engine());
        return blast;
    }

    void Blasts::explode(double x, double y, double z, float power, uint64_t source, bool breakBlocks) const {
        const auto& level = world->ctx().get<Level>();
        if (level.server.events.Explosion(x, y, z, power, source) || power <= 0) {
            return;
        }
        const Blast blast = prepare(x, y, z, power, source, breakBlocks);
        const BrickTable none;
        apply(blast, tracedBlocks(level.blocks(), none, blast));
    }

    void Blasts::queue(double x, double y, double z, float power, uint64_t source, bool breakBlocks) const {
        if (world->ctx().get<Level>().server.events.Explosion(x, y, z, power, source) || power <= 0) {
            return;
        }
        auto blast = prepare(x, y, z, power, source, breakBlocks);
        world->ctx().get<PendingBlasts>().blasts.push_back(std::move(blast));
    }

    void Blasts::run() const {
        auto& pending = world->ctx().get<PendingBlasts>();
        if (pending.blasts.empty()) {
            return;
        }
        auto blasts = std::exchange(pending.blasts, {});
        for (auto& blast : blasts) {
            blast.coarse = blasts.size() > kCoarseBlasts;
        }
        std::vector<std::vector<Block>> broken(blasts.size());
        const ChunkManager& blocks = world->ctx().get<Level>().blocks();
        pending.bricks.reset(blasts);
        world->ctx().get<Level>().server.workers.ParallelFor(blasts.size(), [&](size_t i) {
            broken[i] = tracedBlocks(blocks, pending.bricks, blasts[i]);
        });
        pending.bricks.clear();
        for (size_t i = 0; i < blasts.size(); ++i) {
            apply(blasts[i], broken[i]);
        }
    }

    void Blasts::breakBlocks(const Blast& blast, const std::vector<Block>& broken) const {
        const auto& level = world->ctx().get<Level>();
        const bool drops = level.rule("dotiledrops");
        const bool decay = !blast.fromTnt || level.rule("tntexplosiondropdecay");
        for (const auto& at : broken) {
            const uint16_t id = level.block(at);
            if (id == BlockRegistry::kAir) {
                continue; // an earlier explosion of this tick took it
            }
            const bool lit = BlockRegistry::Instance().Name(id) == "minecraft:tnt";
            if (drops && !lit) {
                level.server.drops.Drop({level.dimension, at.x, at.y, at.z}, id,
                                        {std::string(), decay ? blast.power : 1.0f, nullptr});
            }
            level.setBlock(at.x, at.y, at.z, BlockRegistry::kAir);
            if (lit) {
                const int fuse = 10 + world->ctx().get<Random>().below(20);
                Spawner(*world).tnt(at.x + 0.5, at.y, at.z + 0.5, fuse);
            }
        }
    }

    void Blasts::hitPlayers(const Blast& blast, double reach) const {
        const bool effects = world->ctx().get<Budget>().blastEffects-- > 0;
        for (Session* player : world->ctx().get<Level>().players()) {
            const double dx = player->X() - blast.x, dy = player->Y() - 1.0 - blast.y,
                         dz = player->Z() - blast.z;
            const double squared = dx * dx + dy * dy + dz * dz;
            if (effects && squared < 256.0 * 256.0) {
                player->SendLevelEvent(blast.power >= 2.0f ? 16400 : 16390, blast.x, blast.y, blast.z, 0);
                player->PlaySound("Explode", blast.x, blast.y, blast.z);
            }
            const double distance = std::sqrt(squared);
            if (distance < reach && player->GameMode() != 1 && !player->Spectator()) {
                const double impact = 1.0 - distance / reach;
                player->Damage(damageAt(impact, reach), Session::DamageCause::Explosion, blast.x, blast.z,
                               blast.sourceType, nullptr, static_cast<float>(impact));
            }
        }
    }

    void Blasts::hitActors(const Blast& blast, double reach) const {
        const Combat combat(*world);
        world->ctx().get<Grid>().within(*world, blast.x, blast.z, reach, [&](entt::entity actor) {
            if (world->get<ActorId>(actor).value == blast.source || world->all_of<Dying>(actor)) {
                return;
            }
            const auto& position = world->get<Position>(actor);
            const double dx = position.x - blast.x, dy = position.y - blast.y, dz = position.z - blast.z;
            const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance >= reach) {
                return;
            }
            const double impact = 1.0 - distance / reach;
            if (world->any_of<Creature, EndCrystal>(actor)) {
                combat.hurt(actor, {damageAt(impact, reach), blast.x, blast.z});
                return;
            }
            const double length = std::max(0.01, distance);
            auto& velocity = world->get<Velocity>(actor);
            velocity.x += dx / length * impact;
            velocity.y += dy / length * impact;
            velocity.z += dz / length * impact;
            world->emplace_or_replace<Pushed>(actor);
        });
    }

    void Blasts::apply(const Blast& blast, const std::vector<Block>& broken) const {
        breakBlocks(blast, broken);
        const double reach = blast.power * 2.0;
        hitPlayers(blast, reach);
        hitActors(blast, reach);
    }
}
