#include "client/systems/model/EntityTracker.hpp"
#include "util/SimClock.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main() {
    using perlin::SimClock;
    SimClock::EnterVirtual();
    perlin::entity::EntityTracker actors;
    auto spawn = [&](int runtime, int unique) {
        actors.AddPlayer(runtime, unique, "uuid", "name", {1, 2, 3}, 0, 0, 0, 0, "");
    };
    spawn(1, 42);
    actors.SetSpectator(1, true);
    assert(!actors.Snapshot().front().spectator);
    actors.SetSpectator(42, true);
    assert(actors.Snapshot().front().spectator);
    actors.SetSpectator(42, false);
    assert(!actors.Snapshot().front().spectator);
    actors.SetSpectator(42, true);
    actors.SetHealth(1, 0);
    actors.Remove(42);
    assert(actors.Snapshot().size() == 1);
    spawn(2, 42);
    assert(!actors.Snapshot().front().spectator);
    assert(actors.Count() == 1 && actors.Snapshot().front().runtimeId == 2);
    actors.SetHealth(2, 0);
    actors.SetHealth(2, 10);
    actors.Remove(42);
    assert(actors.Count() == 0);

    for (int id = 1; id <= 128; ++id) {
        spawn(id, id);
        actors.SetHealth(id, 0);
        actors.Remove(id);
    }
    SimClock::Advance(1099);
    assert(actors.Snapshot().size() == 128);
    SimClock::Advance(2);
    assert(actors.Snapshot().empty());

    actors.SetViewer(999, {4, 0, 0});
    for (int id = 1; id <= 128; ++id) {
        actors.AddItem(id, id, {0, 0, 0}, "stone", 1, 0, 0, false);
        actors.Pickup(id, 999);
        actors.Remove(id);
    }
    SimClock::Advance(80);
    const auto items = actors.Snapshot();
    assert(items.size() == 128);
    for (const auto& item : items) {
        assert(item.scale == 0.5f && item.pos.x == 1.0);
    }
    actors.RemoveRuntime(1);
    spawn(1, 1000);
    SimClock::Advance(81);
    assert(actors.Snapshot().size() == 1 && actors.Snapshot().front().uniqueId == 1000);
    actors.Clear();
    assert(actors.Snapshot().empty());
    const auto checkBosses = [&] {
        std::vector<uint64_t> expected;
        actors.Visit([&](const auto& actor) {
            if (actor.type == "minecraft:wither" || actor.type == "minecraft:ender_dragon") {
                expected.push_back(actor.runtimeId);
            }
        });
        const auto boss = actors.nearestBoss({}, 256);
        assert(boss.has_value() == !expected.empty());
        if (boss) {
            assert(boss->runtimeId == expected.back());
        }
    };
    const auto add = [&](int id, const char* type) {
        actors.AddEntity(id, id, type, {}, 0, 0, 0, 0, 1, 0, 0, 0, true);
    };
    checkBosses();
    add(1, "minecraft:wither");
    checkBosses();
    actors.SetHealth(1, 150);
    assert(actors.nearestBoss({256, 0, 0}, 256)->progress == 0.5f);
    assert(!actors.nearestBoss({257, 0, 0}, 256));
    add(2, "minecraft:ender_dragon");
    checkBosses();
    for (int i = 3; i < 512; ++i) {
        add(i, "minecraft:cow");
        if (i % 16 == 0) {
            checkBosses();
        }
    }
    add(2, "minecraft:cow");
    checkBosses();
    perlin::entity::LocalActor local;
    local.type = "minecraft:wither";
    const auto localId = perlin::entity::kLocalActorIdBase;
    assert(actors.UpsertLocalActor(localId, local));
    checkBosses();
    local.type = "minecraft:cow";
    assert(actors.UpsertLocalActor(localId, local));
    actors.RemoveRuntime(1);
    checkBosses();
    actors.Clear();
    checkBosses();
    SimClock::ExitVirtual();
}
