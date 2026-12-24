#pragma once
#include "client/systems/actor/component/shared/AttackAnimation.hpp"
#include "client/systems/actor/component/shared/OfferFlower.hpp"
#include "client/systems/actor/component/shared/ShulkerShell.hpp"
#include "client/systems/actor/component/shared/WardenSenses.hpp"
#include "client/systems/actor/component/shared/WitherState.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void tickMobStates(Query<ReadWrite<AttackAnimation>> attacks, Query<ReadWrite<OfferFlower>> flowers,
                       Query<ReadWrite<ShulkerShell>> shells, Query<ReadWrite<WitherState>> withers,
                       Query<ReadWrite<WardenSenses>> wardens);
}
