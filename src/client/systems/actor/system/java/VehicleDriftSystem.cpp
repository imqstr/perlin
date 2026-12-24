#include "client/systems/actor/system/java/VehicleDriftSystem.hpp"

namespace perlin::entity {
    void driftVehicles(Query<ReadWrite<Transform>, ReadWrite<Velocity>, Read<ServerVehicle>,
                             Without<Interpolation>, Maybe<OnGround>>
                           vehicles) {
        for (const auto [actor, transform, velocity, vehicle] : vehicles.each()) {
            if (!vehicle.drifts || vehicle.steered) {
                continue;
            }
            transform.pos += velocity.vel;
            if (vehicles.has<OnGround>(actor)) {
                velocity.vel *= 0.5;
            }
            velocity.vel *= glm::dvec3(0.9900000095367432, 0.949999988079071, 0.9900000095367432);
        }
    }
}
