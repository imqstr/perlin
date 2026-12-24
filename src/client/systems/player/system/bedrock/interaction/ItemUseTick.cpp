#include "client/systems/player/system/bedrock/interaction/ItemUseTick.hpp"

#include "client/systems/player/system/bedrock/interaction/BrushTargetSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/ChargedCrossbowSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/ServerUseStopSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseButtonSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseCompletionSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseEndActionSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseIntentSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseItemChangeSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UsePressSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseReleaseSystem.hpp"
#include "client/systems/player/system/bedrock/interaction/UseStartActionSystem.hpp"

namespace perlin::interaction {
    namespace {
        constexpr System settle[]{system<cancelChangedUse>};
        constexpr System beforeMovement[]{
            system<forgetReleasedUse>, system<holdBackChargedCrossbow>, system<requestPressedUse>,
            system<requestUseRelease>, system<requestServerUseStop>,    system<requestUseCompletion>,
        };
        constexpr System afterAim[]{system<requestBrushStop>};
        constexpr System click[]{system<requestUse>};
        constexpr System release[]{system<requestUseRelease>};

        constexpr System start[]{system<applyUseStart>};
        constexpr System end[]{system<applyUseEnd>};
    }

    const ItemUseSystems bedrockItemUse{beforeMovement, afterAim, click, release};
    const std::span<const System> settleUse{settle};
    const std::span<const System> startUse{start};
    const std::span<const System> endUse{end};
}
