#include "client/systems/player/system/ItemUseTick.hpp"

#include "client/systems/player/system/BrushTargetSystem.hpp"
#include "client/systems/player/system/ChargedCrossbowSystem.hpp"
#include "client/systems/player/system/ServerUseStopSystem.hpp"
#include "client/systems/player/system/UseButtonSystem.hpp"
#include "client/systems/player/system/UseCompletionSystem.hpp"
#include "client/systems/player/system/UseEndActionSystem.hpp"
#include "client/systems/player/system/UseIntentSystem.hpp"
#include "client/systems/player/system/UseItemChangeSystem.hpp"
#include "client/systems/player/system/UsePressSystem.hpp"
#include "client/systems/player/system/UseReleaseSystem.hpp"
#include "client/systems/player/system/UseStartActionSystem.hpp"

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
