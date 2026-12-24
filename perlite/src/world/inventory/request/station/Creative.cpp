#include "world/inventory/request/Actions.hpp"

namespace perlin::server::stackrequest {
    bool TakeCreative(StackWork& work, const Action& action) {
        if (!work.creative || !work.OpenResult(Slot::CreativeOutput))
            return false;
        work.inventory.output = work.inventory.MakeCreativeStack(action.itemId);
        return !work.inventory.output.Empty();
    }
}
