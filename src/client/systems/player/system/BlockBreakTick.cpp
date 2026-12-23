#include "client/systems/player/system/BlockBreakTick.hpp"

#include "client/systems/player/system/BreakDelaySystem.hpp"
#include "client/systems/player/system/BreakStartActionSystem.hpp"
#include "client/systems/player/system/BreakStartIntentSystem.hpp"
#include "client/systems/player/system/BreakStopActionSystem.hpp"
#include "client/systems/player/system/BreakStopIntentSystem.hpp"
#include "client/systems/player/system/MiningSystem.hpp"

namespace perlin::interaction {
    namespace {
        constexpr System stopIntents[]{system<ageBreakDelay>, system<requestBreakStop>};
        constexpr System startIntents[]{system<requestBreakStart>};
        constexpr System mining[]{system<mineBlock>};

        constexpr System start[]{system<applyBreakStart>};
        constexpr System stop[]{system<applyBreakStop>};
    }

    const BlockBreakSystems bedrockBlockBreaking{stopIntents, startIntents, mining};
    const std::span<const System> startBreak{start};
    const std::span<const System> stopBreak{stop};
}
