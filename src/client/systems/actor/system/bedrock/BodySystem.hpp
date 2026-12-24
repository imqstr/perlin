#pragma once
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/component/bedrock/BodyControl.hpp"
#include "client/systems/actor/component/bedrock/Driven.hpp"
#include "client/systems/actor/component/bedrock/HurtTime.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void moveBody(const Actor& e, const ActorPose& pose, const PreviousTransform& previous, bool hurt,
                  MobMotion& motion, BodyControl& control);

    void countHurt(Query<ReadWrite<HurtTime>> hurt, Change<HurtTime> times);
    void moveBodies(Query<Read<Actor>, Read<Transform>, Read<PreviousTransform>, ReadWrite<MobMotion>,
                          ReadWrite<BodyControl>, Without<Driven>, Maybe<HurtTime>>
                        mobs,
                    Change<Driven> driven);
}
