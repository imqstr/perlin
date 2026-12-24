#include "client/systems/player/system/bedrock/travel/BlockSlowdownSystem.hpp"

#include "world/movement/BlockSlowdown.hpp"

#include <optional>

namespace perlin::movement {
    namespace bds = physics::bds;

    void getStuckInBlocks(Query<ReadWrite<physics::State>, Read<InsideBlocks>,
                                Maybe<Creative, StatusEffects, StuckInBlock, WasFlying>>
                              actors,
                          Change<StuckInBlock> stuck) {
        for (const auto [actor, state, inside] : actors.each()) {
            if (!inside.web && !inside.powderSnow && !inside.berryBush) {
                continue;
            }
            const auto* earlier = actors.find<StuckInBlock>(actor);
            auto multiplier = earlier ? earlier->multiplier : bds::Float3{};
            std::optional<bool> first;
            if (inside.web) {
                bds::AccumulateBlockSlowdown(multiplier, {0.25f, 0.05f, 0.25f}, first);
            }
            if (inside.powderSnow) {
                bds::AccumulateBlockSlowdown(multiplier, {0.9f, 1.5f, 0.9f}, first);
            }
            if (inside.berryBush) {
                bds::AccumulateBlockSlowdown(multiplier, {0.8f, 0.75f, 0.8f}, first);
            }
            bds::ApplyPlayerSlowdownImmunity(multiplier, first, actors.has<WasFlying>(actor),
                                             actors.has<Creative>(actor));
            if (!first) {
                stuck.remove(actor);
                continue;
            }
            const auto* status = actors.find<StatusEffects>(actor);
            if (status && status->weaving && !inside.powderSnow && !inside.berryBush) {
                multiplier = {0.5f, 0.25f, 0.5f};
            }
            bds::AdjustSlowdownFallDistance(*first, state.fallDistance);
            stuck.put(actor, {multiplier});
        }
    }
}
