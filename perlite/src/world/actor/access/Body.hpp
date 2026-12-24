#pragma once
#include "world/actor/Turn.hpp"
#include "world/actor/component/Baby.hpp"
#include "world/actor/component/Definition.hpp"
#include "world/actor/component/SizeClass.hpp"
#include "world/actor/mob/MobDef.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // An actor's hitbox and the scale of its model.
    struct Body {
        float width = 0.6f, height = 1.8f, scale = 1.0f;
    };

    Body bodyOf(const MobDef& def, const SizeClass* size, bool baby);

    using Shape = Maybe<Definition, SizeClass, Baby>;

    // Works for a system that asks for Shape.
    template <class Source> Body bodyOf(const Source& source, entt::entity actor) {
        return bodyOf(*source.template find<Definition>(actor)->def, source.template find<SizeClass>(actor),
                      source.template find<Baby>(actor) != nullptr);
    }
    inline Body bodyOf(const entt::registry& world, entt::entity actor) {
        return bodyOf(*world.get<Definition>(actor).def, world.try_get<SizeClass>(actor),
                      world.all_of<Baby>(actor));
    }
}
