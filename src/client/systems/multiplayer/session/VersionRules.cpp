#include "client/systems/multiplayer/session/VersionRules.hpp"

#include "world/item/Items.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/java/1.8.9/Interaction.hpp"

#include <algorithm>
#include <utility>

namespace perlin::session {
    namespace {
        float eyeHeight(const EyePose& pose, float standing, float sneaking) {
            if (pose.gliding || pose.horizontal) {
                return 0.4f;
            }
            if (pose.sneaking) {
                return sneaking;
            }
            return pose.sleeping ? 0.2f : standing;
        }

        std::optional<double> bedrockEntityMargin(std::string_view) {
            return static_cast<double>(0.1f);
        }

        std::optional<double> modernEntityMargin(std::string_view type) {
            const bool fireball = type == "minecraft:fireball" || type == "minecraft:small_fireball" ||
                                  type == "minecraft:wither_skull" || type == "minecraft:dragon_fireball";
            return fireball ? 1.0 : 0.0;
        }

        int dueBedrockTicks(double& clock, double seconds) {
            clock += std::min(seconds, static_cast<double>(0.1f));
            int due = 0;
            for (; clock >= physics::kTickSeconds; ++due) {
                clock -= physics::kTickSeconds;
            }
            return due;
        }

        const VersionRules java189{
            .eyeHeight =
                [](const physics::State&, const EyePose& pose) {
                    return eyeHeight(pose, 1.62f, 1.62f - 0.08f);
                },
            .standingEye = 1.62f,
            .pick = {.entityMargin = physics::java189::PickRadius, .farEntityCoversBlock = true},
            .playerModel = PlayerModel::Java189,
            .hud = ui::HudStyle::Java,
            .dueTicks = physics::java189::AdvanceTickClock,
            .maxDurability = items::javaDurability,
            .presence = PlayerPresence::Listed,
            .playerTicksFirst = true,
            .everyUseSlows = true,
            .settlesUseInTick = true,
            .wholeMouseCounts = true,
            .catchesUpLongFrames = true,
            .serverCompletion = true,
            .serverEndsEffects = true,
            .scoreboardNameTags = true,
            .fixedBiomeClimate = true,
            .respawnReplacesWorld = true,
            .bottomY = 0,
            .topY = 255,
        };

        const VersionRules java1122{
            .eyeHeight =
                [](const physics::State& state, const EyePose& pose) {
                    return physics::java1122::EyeHeight(state, pose.sneaking, pose.sleeping, pose.gliding);
                },
            .standingEye = 1.62f,
            .pick = {.entityMargin = modernEntityMargin, .farEntityCoversBlock = true},
            .playerModel = PlayerModel::Java1122,
            .hud = ui::HudStyle::Java,
            .dueTicks = physics::java189::AdvanceTickClock,
            .maxDurability = items::javaDurability,
            .offhand = true,
            .attackCooldown = true,
            .everyUseSlows = true,
            .wholeMouseCounts = true,
            .catchesUpLongFrames = true,
            .serverCompletion = true,
            .serverEndsEffects = true,
            .advancements = AdvancementsScreen::List,
            .scoreboardNameTags = true,
            .fixedBiomeClimate = true,
            .respawnReplacesWorld = true,
            .bottomY = 0,
            .topY = 255,
        };

        const VersionRules java1201{
            .eyeHeight =
                [](const physics::State&, const EyePose& pose) {
                    return eyeHeight(pose, 1.62f, 1.27f);
                },
            .standingEye = 1.62f,
            .pick = {.entityMargin = modernEntityMargin, .farEntityCoversBlock = true},
            .playerModel = PlayerModel::Java1201,
            .hud = ui::HudStyle::Java,
            .dueTicks = physics::java189::AdvanceTickClock,
            .maxDurability = items::javaDurability,
            .presence = PlayerPresence::LoadedChunk,
            .offhand = true,
            .attackCooldown = true,
            .everyUseSlows = true,
            .wholeMouseCounts = true,
            .catchesUpLongFrames = true,
            .serverCompletion = true,
            .serverEndsEffects = true,
            .advancements = AdvancementsScreen::Tree,
            .statistics = true,
            .scoreboardNameTags = true,
            .fixedBiomeClimate = true,
            .respawnReplacesWorld = true,
            .bottomY = -64,
            .topY = 319,
        };
    }

    const VersionRules bedrockRules{
        .eyeHeight =
            [](const physics::State&, const EyePose& pose) {
                return eyeHeight(pose, 1.62001f, 1.62001f - 0.35f);
            },
        .standingEye = 1.62001f,
        .pick = {.entityMargin = bedrockEntityMargin, .entityNeedsLead = true},
        .playerModel = PlayerModel::Bedrock,
        .hud = ui::HudStyle::Bedrock,
        .dueTicks = dueBedrockTicks,
        .maxDurability = items::bedrockDurability,
        .easesEyeHeight = true,
        .emotes = true,
        .depthStrider = 7,
        .bedrockPoses = true,
        .solidActors = true,
        .hidesSpectators = true,
        .waitsForSpawnTerrain = true,
        .keepsPictureBetweenWorlds = true,
        .worldOptions = true,
        .limitsAdventureOutline = true,
        .shulkerLid = physics::bedrockShulkerLid,
        .bottomY = -64,
        .topY = 319,
    };

    const VersionRules& javaRules(java::Version version) {
        switch (version) {
        case java::Version::Release189:
            return java189;
        case java::Version::Release1122:
            return java1122;
        case java::Version::Release1201:
            return java1201;
        }
        std::unreachable();
    }
}
