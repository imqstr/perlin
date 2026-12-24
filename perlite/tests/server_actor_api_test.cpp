#include "test_util.hpp"
#include "support/ServerAccess.hpp"
#include "server/Server.hpp"
#include <algorithm>
#include <limits>
using namespace perlin::server;
using namespace perlin::server::testaccess;
int main() {
    ServerConfig config;
    config.generator = "flat";
    config.loopbackOnly = true;
    config.worldStorage = "none";
    config.maxThreads = 2;
    config.hostPluginsProvided = true;
    config.hostPlugins.clear();
    Server server(config);
    std::string error;
    if (!server.Start(error)) {
        std::fprintf(stderr, "server: %s\n", error.c_str());
        return 1;
    }
    const std::string owner = "actor_api_test", directory = "";
    PluginCall ctx{owner, directory};
    auto types = Call<abi::Op::ServerActorTypes>(server, ctx);
    CHECK(types && std::ranges::find(types->types, "minecraft:pig") != types->types.end());
    CHECK(server.dimensions.World(0).Load({0, 0}));
    CHECK(server.dimensions.World(1).Load({0, 0}));
    abi::ServerSpawnSpec r;
    r.type = "minecraft:pig";
    r.dimension = abi::Dimension::Nether;
    r.x = 3.5;
    r.y = 70;
    r.z = 3.5;
    r.name = "Test pig";
    r.baby = true;
    r.yaw = 45;
    auto id = Call<abi::Op::ServerActorSpawn>(server, ctx, r);
    CHECK(id);
    if (id) {
        auto actor = Call<abi::Op::ServerActorGet>(server, ctx, {*id});
        CHECK(actor && actor->entity.dimension == abi::Dimension::Nether && actor->entity.baby &&
              actor->name == r.name && actor->entity.yaw == 45);
        auto nearby = Call<abi::Op::ServerActorQuery>(server, ctx, {r.dimension, 3.5, 70, 3.5, 5, "pig", 16});
        CHECK(nearby && std::ranges::any_of(nearby->actors, [&](const auto& a) {
                  return a.entity.id == *id;
              }));
        auto other = Call<abi::Op::ServerActorQuery>(server, ctx,
                                                     {abi::Dimension::Overworld, 3.5, 70, 3.5, 5, "pig", 16});
        CHECK(other && std::ranges::none_of(other->actors, [&](const auto& a) {
                  return a.entity.id == *id;
              }));
        CHECK(Call<abi::Op::ServerActorPoseSet>(server, ctx, {*id, 4.5, 71, 4.5, 90, 15, 60, false}));
        CHECK(Call<abi::Op::ServerActorAppearanceSet>(server, ctx, {*id, "", false, true}));
        CHECK(Call<abi::Op::ServerActorVitalsSet>(server, ctx, {*id, 22, 40}));
        actor = Call<abi::Op::ServerActorGet>(server, ctx, {*id});
        CHECK(actor && actor->entity.x == 4.5 && actor->entity.y == 71 && actor->pitch == 15 &&
              actor->headYaw == 60 && actor->name.empty() && !actor->entity.baby &&
              actor->entity.health == 22 && actor->entity.maxHealth == 40);
        CHECK(!Call<abi::Op::ServerActorVitalsSet>(server, ctx, {*id, 41, 40}));
        abi::ServerProjectileSpec shot;
        shot.kind = abi::ServerProjectileKind::Arrow;
        shot.dimension = r.dimension;
        shot.x = 4;
        shot.y = 72;
        shot.z = 4;
        shot.vz = 1;
        shot.owner = *id;
        auto projectile = Call<abi::Op::ServerProjectileSpawn>(server, ctx, shot);
        CHECK(projectile);
        if (projectile) {
            auto state = Call<abi::Op::ServerActorGet>(server, ctx, {*projectile});
            CHECK(state && state->entity.type == "minecraft:arrow" && state->entity.dimension == r.dimension);
        }
        shot.dimension = abi::Dimension::Overworld;
        CHECK(!Call<abi::Op::ServerProjectileSpawn>(server, ctx, shot));
        CHECK(Call<abi::Op::ServerFallingBlockSpawn>(server, ctx, {r.dimension, 5, 73, 5, "sand"}));
        CHECK(Call<abi::Op::ServerCrystalSpawn>(server, ctx, {r.dimension, 6, 73, 6, true}));
    }
    if (id) {
        CHECK(Call<abi::Op::ServerActorTraitsSet>(server, ctx, {*id, false, 4.5f, true}));
        auto traits = Call<abi::Op::ServerActorTraitsGet>(server, ctx, {*id});
        CHECK(traits && !traits->aiEnabled && traits->attackDamage == 4.5f && traits->growthPaused);
        CHECK(!Call<abi::Op::ServerActorTraitsSet>(server, ctx, {*id, true, -2, false}));
    }
    abi::ServerRegionSpec region{abi::Dimension::Overworld, 1, 70, 1, 2, 1, 1};
    auto snapshot = Call<abi::Op::ServerRegionRead>(server, ctx, region);
    CHECK(snapshot && snapshot->indices.size() == 2);
    if (snapshot && snapshot->indices.size() == 2) {
        auto first = snapshot->palette.at(snapshot->indices[0]);
        abi::ServerBlocksApplyRequest edits{
            region.dimension,
            {{1, 70, 1, "stone", {}, true, first.runtimeId}, {2, 70, 1, "not_a_block", {}, false, 0}}};
        CHECK(!Call<abi::Op::ServerBlocksApply>(server, ctx, edits));
        auto unchanged = Call<abi::Op::ServerRegionRead>(server, ctx, region);
        CHECK(unchanged && unchanged->palette.at(unchanged->indices[0]).runtimeId == first.runtimeId);
        edits.edits.pop_back();
        CHECK(Call<abi::Op::ServerBlocksApply>(server, ctx, edits));
        auto changed = Call<abi::Op::ServerRegionRead>(server, ctx, region);
        CHECK(changed && changed->palette.at(changed->indices[0]).name == "minecraft:stone");
    }
    abi::ServerRecipeSpec recipe{"test:planks", 0, 0, {"stone"}, "oak_planks", 2};
    auto recipeId = Call<abi::Op::ServerRecipeRegister>(server, ctx, recipe);
    CHECK(recipeId);
    const std::string otherOwner = "other";
    PluginCall other{otherOwner, directory};
    auto list = Call<abi::Op::ServerRecipeList>(server, ctx);
    CHECK(list && list->recipes.size() == 1);
    CHECK(!Call<abi::Op::ServerRecipeRemove>(server, other, {recipe.id}));
    CHECK(Call<abi::Op::ServerRecipeRemove>(server, ctx, {recipe.id}));
    r.x = std::numeric_limits<double>::quiet_NaN();
    CHECK(!Call<abi::Op::ServerActorSpawn>(server, ctx, r));
    server.Stop();
    return g_failed ? 1 : 0;
}
