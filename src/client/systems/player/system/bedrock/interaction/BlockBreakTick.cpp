#include "client/systems/player/system/bedrock/interaction/BlockBreakTick.hpp"

#include "client/systems/player/system/bedrock/interaction/BreakDelaySystem.hpp"
#include "client/systems/player/system/bedrock/interaction/BreakStartActionSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/BreakStartIntentSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/BreakStopActionSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/BreakStopIntentSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/MiningSystem.hpp"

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
