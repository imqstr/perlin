#pragma once
#include "client/systems/hud/HudStyle.hpp"
#include "client/systems/actor/PlayerModel.hpp"
#include "network/java/JavaVersions.hpp"
#include "world/item/ItemDefinition.hpp"
#include "world/movement/ShulkerLid.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace perlin {
    // When a client ticks its own player. A listed player is lost together with its chunk.
    enum class PlayerPresence : uint8_t { Always, Listed, LoadedChunk };
    enum class AdvancementsScreen : uint8_t { None, List, Tree };
}

namespace perlin::physics {
    struct State;
}

namespace perlin::session {
    struct EyePose {
        bool sneaking = false, sleeping = false, gliding = false;
        bool horizontal = false;
    };

    struct PickRules {
        // How much the entity's box grows, or none when the crosshair passes through it.
        std::optional<double> (*entityMargin)(std::string_view type);
        // An entity out of its own reach still covers the block behind it.
        bool farEntityCoversBlock = false;
        // An entity must be nearer than the block by its margin.
        bool entityNeedsLead = false;
        // The ray of 1.8.9, which ignores liquids and reaches entities no further than the last cell of air.
        bool traces189 = false;
    };

    struct VersionRules {
        float (*eyeHeight)(const physics::State& state, const EyePose& pose);
        float standingEye;
        PickRules pick;
        PlayerModel playerModel;
        ui::HudStyle hud;
        // Adds a frame to the clock and takes out the whole ticks.
        int (*dueTicks)(double& clock, double seconds);
        int (*maxDurability)(const items::ItemDefinition& item);
        PlayerPresence presence = PlayerPresence::Always;
        bool easesEyeHeight = false;
        bool playerTicksFirst = false;
        bool offhand = false;
        bool attackCooldown = false;
        bool everyUseSlows = false;
        bool settlesUseInTick = false;
        bool emotes = false;
        // The enchantment's numeric ID.
        int depthStrider = 8;
        bool turnsInDouble = false;
        bool catchesUpLongFrames = false;
        bool serverCompletion = false;
        bool bedrockPoses = false;
        bool solidActors = false;
        bool hidesSpectators = false;
        bool waitsForSpawnTerrain = false;
        bool keepsPictureBetweenWorlds = false;
        AdvancementsScreen advancements = AdvancementsScreen::None;
        bool statistics = false;
        bool worldOptions = false;
        bool scoreboardNameTags = false;
        bool limitsAdventureOutline = false;
        bool fixedBiomeClimate = false;
        bool respawnReplacesWorld = false;
        physics::ShulkerLidRules shulkerLid;
        int bottomY, topY;
        // The ticks of the world are counted while the player waits to spawn in it.
        bool ticksBeforeSpawn = false;
    };

    extern const VersionRules bedrockRules;
    const VersionRules& javaRules(java::Version version);
}
