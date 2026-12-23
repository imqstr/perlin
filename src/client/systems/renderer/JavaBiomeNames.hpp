#pragma once
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"

namespace perlin {
    // Java 1.20.1 names its biomes in the login packet. Give the session the biomes the renderer can tint.
    // False while the renderer is still loading them.
    inline bool NameJavaBiomes(java::GameSession& session, const LevelRenderer* levelRenderer) {
        if (!levelRenderer || !levelRenderer->Tints().Ready())
            return false;
        const auto& tints = levelRenderer->Tints();
        for (int id = 0; id <= UINT8_MAX; ++id) {
            const auto name = tints.NameForId(id);
            if (tints.IdForName(name) == id)
                session.javaWorld.SetBiomeName(id, name);
        }
        return true;
    }
}
