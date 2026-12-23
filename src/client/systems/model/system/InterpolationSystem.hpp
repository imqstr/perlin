#pragma once
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/DroppedItem.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "client/systems/model/component/Interpolation.hpp"
#include "client/systems/model/component/LocalOnly.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "client/systems/model/component/Self.hpp"
#include "client/systems/model/component/Transform.hpp"
#include "client/systems/model/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void interpolate(Query<Read<Velocity>, ReadWrite<Transform>, ReadWrite<Interpolation>,
                           Without<Collected, DroppedItem, Falling, LocalOnly, Self>, Maybe<Projectile>>
                         moving,
                     Change<Interpolation> interpolations);
    void interpolateTo(entt::registry& world, entt::entity actor, const Interpolation::Target& target);
}
