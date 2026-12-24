#include "client/systems/player/system/bedrock/interaction/BrushTargetSystem.hpp"

namespace perlin::interaction {
    void requestBrushStop(Query<Read<UseInput>, Read<UseTarget>, Read<UsingItem>> users,
                          Change<EndUseRequest> requests) {
        for (const auto [actor, input, target, use] : users.each()) {
            if (use.brushedBlock &&
                (!input.held || target.use != blockuse::Use::Brush || target.cell != *use.brushedBlock)) {
                requests.put(actor, EndUseRequest::Release);
            }
        }
    }
}
