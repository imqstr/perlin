#include "world/actor/access/Body.hpp"

#include "world/actor/component/SizeClass.hpp"
#include "world/actor/mob/MobDef.hpp"

namespace perlin::server::actor {
    Body bodyOf(const MobDef& def, const SizeClass* size, bool baby) {
        if (size) {
            // The client works out the size of the model from the variant.
            return {size->width, size->height, 1.0f};
        }
        const float scale = def.scale > 0 ? def.scale : 1.0f;
        if (!baby) {
            return {def.width, def.height, scale};
        }
        return {def.babyWidth > 0 ? def.babyWidth : def.width * 0.5f,
                def.babyHeight > 0 ? def.babyHeight : def.height * 0.5f,
                def.babyScale > 0 ? def.babyScale : scale * 0.5f};
    }
}
