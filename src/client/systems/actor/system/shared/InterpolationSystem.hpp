#pragma once
#include "client/systems/actor/component/shared/Collected.hpp"
#include "client/systems/actor/component/shared/DroppedItem.hpp"
#include "client/systems/actor/component/shared/Falling.hpp"
#include "client/systems/actor/component/shared/Interpolation.hpp"
#include "client/systems/actor/component/shared/LocalOnly.hpp"
#include "client/systems/actor/component/shared/Projectile.hpp"
#include "client/systems/actor/component/shared/Self.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "client/systems/actor/component/shared/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void interpolate(Query<Read<Velocity>, ReadWrite<Transform>, ReadWrite<Interpolation>,
                           Without<Collected, DroppedItem, Falling, LocalOnly, Self>, Maybe<Projectile>>
                         moving,
                     Change<Interpolation> interpolations);
    void interpolateTo(entt::registry& world, entt::entity actor, const Interpolation::Target& target);
}
