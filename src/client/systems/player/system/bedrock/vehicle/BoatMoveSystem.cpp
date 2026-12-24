#include "client/systems/player/system/bedrock/vehicle/BoatMoveSystem.hpp"

#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    void moveBoats(Query<ReadWrite<Position>, ReadWrite<Velocity>, ReadWrite<physics::bds::RecoveryState>,
                         Read<BoatSize>, Maybe<OnGround>>
                       boats,
                   Shared<Terrain> terrain, Change<OnGround> onGround) {
        for (const auto [boat, position, velocity, recovery, size] : boats.each()) {
            const float half = size.width * 0.5f;
            const physics::Box box{position.x - half,        position.y,
                                   position.z - half,        position.x + half,
                                   position.y + size.height, position.z + half};
            const physics::BoxMove moved = physics::MoveBox(*terrain->blocks, box, velocity.x, velocity.y,
                                                            velocity.z, boats.has<OnGround>(boat), recovery);
            position = {moved.x, moved.y, moved.z};
            velocity = {moved.vx, moved.vy, moved.vz};
            onGround.set(boat, moved.onGround);
        }
    }
}
