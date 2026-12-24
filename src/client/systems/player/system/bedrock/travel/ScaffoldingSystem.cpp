#include "client/systems/player/system/bedrock/travel/ScaffoldingSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/PlayerCollision.hpp"
#include "world/movement/Scaffolding.hpp"

namespace perlin::movement {
    namespace {
        auto touch(const physics::World& blocks, const physics::State& state, bool sneaking,
                   const ClimbAbility& ability) {
            return physics::bds::SenseScaffolding(
                physics::collision::CollisionBox(physics::BoundingBox(state, sneaking)),
                [&](int32_t x, int32_t y, int32_t z) {
                    return blocks.ClimberCell(x, y, z);
                },
                ability.powderSnow);
        }
    }

    void senseScaffolding(
        Query<Read<physics::State>, Read<SneakInput>, Read<ClimbAbility>, Maybe<Sneaking>> actors,
        Shared<Terrain> terrain, Change<ScaffoldingContact> contacts) {
        contacts.clear();
        for (const auto [actor, state, sneak, ability] : actors.each()) {
            const auto found = touch(*terrain->blocks, state, actors.has<Sneaking>(actor), ability);
            if (found.inside || found.over || found.ascendable || found.descendable) {
                contacts.put(actor, {.inside = found.inside,
                                     .over = found.over,
                                     .ascendable = found.ascendable,
                                     .descendable = found.descendable,
                                     .descending = sneak.held && found.descendable});
            }
        }
    }

    void descendScaffolding(
        Query<ReadWrite<physics::State>, Read<ScaffoldingContact>, Has<Travelling>, Without<WasFlying>>
            actors) {
        for (const auto [actor, state, contact] : actors.each()) {
            if (contact.descending && contact.descendable) {
                state.vy = -0.15f;
                state.fallDistance = 0;
            }
        }
    }

    void breakFallOnScaffolding(
        Query<ReadWrite<physics::State>, Read<ClimbAbility>, Has<Travelling>, Maybe<SneakInput>> actors,
        Shared<Terrain> terrain) {
        for (const auto [actor, state, ability] : actors.each()) {
            const auto found = touch(*terrain->blocks, state, holdsSneak(actors, actor), ability);
            if (!found.overPowderSnow &&
                (found.inside || found.over || found.ascendable || found.descendable)) {
                state.fallDistance = 0;
            }
        }
    }
}
