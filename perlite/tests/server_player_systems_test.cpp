// The rules that act on players every tick, on plain entities without a server or a client.
#include "test_util.hpp"

#include "network/Connection.hpp"
#include "server/Config.hpp"
#include "server/blocks/BlockWorld.hpp"
#include "server/commands/Console.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/BlockTouch.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/system/BreathSystem.hpp"
#include "server/player/system/ContactSystem.hpp"
#include "server/player/system/EffectSystem.hpp"
#include "server/player/system/FireSystem.hpp"
#include "server/player/system/HungerSystem.hpp"
#include "util/ThreadPool.hpp"

using namespace perlin::server;
using namespace perlin::server::player;

namespace {
    struct NoBlocks final : BlockWorld {
        std::optional<uint16_t> Read(const BlockPos&) const override {
            return std::nullopt;
        }
        uint16_t ReadLiquid(const BlockPos&) const override {
            return 0;
        }
        void Write(const BlockPos&, uint16_t, BlockWrite) override {}
        void WriteLiquid(const BlockPos&, uint16_t) override {}
        void Schedule(BlockTick, const BlockPos&, int) override {}
    };

    entt::entity spawn(entt::registry& world) {
        const entt::entity self = world.create();
        world.emplace<Playing>(self);
        world.emplace<Health>(self);
        world.emplace<Food>(self);
        world.emplace<Effects>(self);
        world.emplace<Hits>(self);
        world.emplace<Air>(self);
        world.emplace<Fall>(self);
        world.emplace<Stride>(self);
        world.emplace<GameMode>(self);
        world.emplace<Surroundings>(self);
        return self;
    }
}

int main() {
    ServerConfig config;
    config.difficulty = 2;
    Console console;
    PlayerList players(console);
    WorldClock clock;
    GameRules rules(players);
    perlin::ThreadPool pool(1);
    EventQueue finished;
    Dimensions dimensions(config, pool, finished);
    Weather weather(rules, dimensions, players);
    NoBlocks blocks;
    BlockTouches touches;

    entt::registry world;
    world.ctx().emplace<World>(World{config, rules, clock, weather, blocks, touches});
    const auto run = [&](perlin::ecs::System system, int ticks = 1) {
        for (int i = 0; i < ticks; ++i) {
            clock.tick++;
            system(world);
        }
    };
    const auto hits = [&](entt::entity who) {
        return std::exchange(world.get<Hits>(who).waiting, {});
    };

    // Regeneration heals every 50 ticks, twice as fast one level up.
    {
        const auto who = spawn(world);
        world.get<Health>(who).value = 10;
        world.get<Effects>(who).active[effect::Regeneration] = {.amplifier = 1, .ticks = 100};
        run(perlin::ecs::system<tickEffects>, 100);
        CHECK(world.get<Health>(who).value == 14);
        CHECK(world.get<Effects>(who).active[effect::Regeneration].ticks == 0);
        CHECK(world.all_of<AttributesChanged>(who));
        world.destroy(who);
    }
    // Poison leaves half a heart, wither does not.
    {
        const auto who = spawn(world);
        world.get<Health>(who).value = 1;
        world.get<Effects>(who).active[effect::Poison] = {.ticks = 25};
        run(perlin::ecs::system<tickEffects>);
        CHECK(hits(who).empty());
        world.get<Effects>(who).active[effect::Wither] = {.ticks = 40};
        run(perlin::ecs::system<tickEffects>);
        const auto dealt = hits(who);
        CHECK(dealt.size() == 1 && dealt[0].cause == DamageCause::Wither);
        world.destroy(who);
    }
    // Exhaustion takes saturation first, then food. Creative players are never hungry.
    {
        const auto who = spawn(world);
        auto& food = world.get<Food>(who);
        food.saturation = 1;
        food.exhaustion = 8.5f;
        run(perlin::ecs::system<getHungry>, 2);
        CHECK(food.saturation == 0 && food.level == 19 && food.exhaustion < 1);
        world.get<GameMode>(who).id = GameMode::Creative;
        food.exhaustion = 8;
        run(perlin::ecs::system<getHungry>);
        CHECK(food.level == 19);
        world.destroy(who);
    }
    // An empty stomach hurts every four seconds, but not to death on normal difficulty.
    {
        const auto who = spawn(world);
        world.get<Food>(who) = {.level = 0, .saturation = 0};
        run(perlin::ecs::system<healOrStarve>, 80);
        const auto dealt = hits(who);
        CHECK(dealt.size() == 1 && dealt[0].cause == DamageCause::Starving);
        world.get<Health>(who).value = 1;
        run(perlin::ecs::system<healOrStarve>, 80);
        CHECK(hits(who).empty());
        world.destroy(who);
    }
    // Breath runs out under water after 16 seconds and comes back in the air.
    {
        const auto who = spawn(world);
        world.get<Surroundings>(who).eyes = touch::Water;
        run(perlin::ecs::system<breathe>, 319);
        CHECK(hits(who).empty());
        run(perlin::ecs::system<breathe>);
        const auto dealt = hits(who);
        CHECK(dealt.size() == 1 && dealt[0].cause == DamageCause::Drowning);
        world.get<Surroundings>(who).eyes = 0;
        run(perlin::ecs::system<breathe>, 75);
        CHECK(world.get<Air>(who).ticks == Air::kFull);
        world.destroy(who);
    }
    // Lava sets on fire, water puts it out, and fire resistance keeps it away.
    {
        const auto who = spawn(world);
        world.get<Fall>(who).distance = 20;
        world.get<Surroundings>(who).feet = touch::Lava;
        run(perlin::ecs::system<catchFire>);
        CHECK(world.all_of<OnFire>(who) && world.get<OnFire>(who).ticks == 300);
        CHECK(world.get<Fall>(who).distance == 0);
        const auto dealt = hits(who);
        CHECK(dealt.size() == 1 && dealt[0].cause == DamageCause::Lava);
        world.get<Surroundings>(who).feet = 0;
        run(perlin::ecs::system<burn>, 20);
        CHECK(hits(who).size() == 1);
        world.get<Surroundings>(who).feet = touch::Water;
        run(perlin::ecs::system<putOutFire>);
        CHECK(!world.all_of<OnFire>(who));
        world.get<Surroundings>(who).feet = touch::Fire;
        world.get<Effects>(who).active[effect::FireResistance] = {.ticks = 100};
        run(perlin::ecs::system<catchFire>);
        CHECK(!world.all_of<OnFire>(who));
        world.destroy(who);
    }
    // Berry bushes scratch only those who move through them.
    {
        const auto who = spawn(world);
        world.get<Surroundings>(who).feet = touch::BerryBush;
        run(perlin::ecs::system<touchBlocks>);
        CHECK(hits(who).empty());
        world.get<Stride>(who).length = 0.1;
        run(perlin::ecs::system<touchBlocks>);
        const auto dealt = hits(who);
        CHECK(dealt.size() == 1 && dealt[0].cause == DamageCause::BerryBush);
        world.destroy(who);
    }
    if (g_failed) {
        return 1;
    }
    std::printf("server_player_systems_test: ok\n");
    return 0;
}
