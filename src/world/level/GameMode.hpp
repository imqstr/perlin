#pragma once

namespace perlin::session {
    enum class GameMode : int {
        Survival = 0,
        Creative = 1,
        Adventure = 2,
        SurvivalViewer = 3,
        CreativeViewer = 4,
        InheritWorld = 5,
        Spectator = 6,
    };

    [[nodiscard]] constexpr GameMode resolveGameMode(GameMode player, GameMode world) noexcept {
        if (player != GameMode::InheritWorld) {
            return player;
        }
        return world == GameMode::InheritWorld ? GameMode::Survival : world;
    }

    [[nodiscard]] constexpr bool spectatorMode(GameMode mode) noexcept {
        // Viewer modes count as spectators without granting no-clip.
        return mode == GameMode::SurvivalViewer || mode == GameMode::CreativeViewer ||
               mode == GameMode::Spectator;
    }
}
