#include "client/systems/player/system/java/BoatSystem.hpp"

#include "network/java/JavaMovement.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace perlin::movement {
    namespace {
        using namespace physics::java1122;
        using physics::java189::Floor;

        template <class Drivers>
        std::optional<RowedBoat> rowedBefore(const Drivers& drivers, entt::entity actor,
                                             const JavaVehicle& vehicle) {
            const auto* boat = drivers.template find<RowedBoat>(actor);
            const bool same = boat && boat->runtime == vehicle.runtime && boat->spawn == vehicle.spawn;
            return same ? std::optional(*boat) : std::nullopt;
        }

        void place(RowedBoat& boat, const JavaVehicle& vehicle) {
            boat.position = vehicle.position;
            boat.yaw = vehicle.yaw;
            boat.pitch = vehicle.pitch;
            boat.onGround = vehicle.onGround;
        }

        bool entersWater(BoatMedium before, BoatMedium now) {
            return before == BoatMedium::Air && now != BoatMedium::Air && now != BoatMedium::Land;
        }

        void drift(RowedBoat& boat, const BoatContact& contact, double gravity) {
            float drag = 0.9f;
            double buoyancy = 0;
            switch (contact.medium) {
            case BoatMedium::Water:
                buoyancy = (contact.surface - boat.position.y) / kBoatHeight;
                break;
            case BoatMedium::Submerged:
                buoyancy = double(0.01f);
                drag = 0.45f;
                break;
            case BoatMedium::FlowingWater:
                gravity = -0.0007;
                break;
            case BoatMedium::Land:
                drag = contact.slipperiness;
                break;
            case BoatMedium::Air:
            case BoatMedium::Unknown:
                break;
            }
            boat.velocity.x *= drag;
            boat.velocity.z *= drag;
            boat.velocity.y += gravity;
            boat.turn *= drag;
            if (buoyancy > 0) {
                boat.velocity.y = (boat.velocity.y + buoyancy * 0.06153846016296973) * 0.75;
            }
        }

        float waterHeight(const physics::World& blocks, const physics::BlockShape& block, int x, int y,
                          int z) {
            if (block.fluid != 1) {
                return 0;
            }
            return blocks.Query(x, y + 1, z).fluid == 1 ? 1.f : block.fluidLevel;
        }

        BoatContact touchWater(const physics::World& blocks, const physics::Box& hull, bool top) {
            const double level = top ? hull.y1 : hull.y0;
            const double limit = level + 0.001;
            BoatContact contact;
            contact.surface = level;
            for (int x = Floor(hull.x0); x < std::ceil(hull.x1); ++x) {
                for (int y = Floor(level); y < std::ceil(limit); ++y) {
                    for (int z = Floor(hull.z0); z < std::ceil(hull.z1); ++z) {
                        const auto block = blocks.Query(x, y, z);
                        if (block.fluid != 1) {
                            continue;
                        }
                        // The client adds the cell coordinate in single precision.
                        const float water = float(y) + waterHeight(blocks, block, x, y, z);
                        if (top) {
                            if (water <= limit) {
                                continue;
                            }
                            if (block.fluidDepth != 0) {
                                return {BoatMedium::FlowingWater, hull.y1};
                            }
                            contact.medium = BoatMedium::Submerged;
                        } else if (water > contact.surface) {
                            contact.medium = BoatMedium::Water;
                            contact.surface = water;
                        }
                    }
                }
            }
            return contact;
        }

        BoatContact touchFloor(const physics::World& blocks, const physics::Box& hull) {
            const physics::Box floor{hull.x0, hull.y0 - 0.001, hull.z0, hull.x1, hull.y0, hull.z1};
            float friction = 0;
            int contacts = 0;
            for (int x = Floor(floor.x0) - 1; x <= std::ceil(floor.x1); ++x) {
                for (int z = Floor(floor.z0) - 1; z <= std::ceil(floor.z1); ++z) {
                    for (int y = Floor(floor.y0) - 1; y <= std::ceil(floor.y1); ++y) {
                        const auto block = blocks.Query(x, y, z);
                        const bool touched =
                            !block.javaLilyPad && std::ranges::any_of(block.boxes, [&](const auto& box) {
                                return physics::java189::Intersects(floor, box.Offset(x, y, z));
                            });
                        if (touched) {
                            friction += block.friction;
                            ++contacts;
                        }
                    }
                }
            }
            if (contacts && friction > 0) {
                return {BoatMedium::Land, 0, friction / contacts};
            }
            return {};
        }

        BoatContact sense1201(const physics::World& blocks, const physics::Box& hull) {
            const auto upper = touchWater(blocks, hull, true);
            if (upper.medium != BoatMedium::Air) {
                return upper;
            }
            const auto lower = touchWater(blocks, hull, false);
            return lower.medium != BoatMedium::Air ? lower : touchFloor(blocks, hull);
        }

        float surfaceAbove(const physics::World& blocks, const physics::Box& hull, double fallSpeed) {
            const int end = static_cast<int>(std::ceil(hull.y1 - fallSpeed));
            for (int y = Floor(hull.y1); y < end; ++y) {
                float height = 0;
                for (int x = Floor(hull.x0); x < std::ceil(hull.x1) && height < 1.f; ++x) {
                    for (int z = Floor(hull.z0); z < std::ceil(hull.z1) && height < 1.f; ++z) {
                        height = std::max(height, waterHeight(blocks, blocks.Query(x, y, z), x, y, z));
                    }
                }
                if (height < 1.f) {
                    return float(y) + height;
                }
            }
            return float(end + 1);
        }
    }

    void boardBoats(Query<Read<JavaVehicle>, Maybe<Immobile>> riders, Change<BoatPassenger> passengers,
                    Change<BoatDriver> drivers) {
        passengers.clear();
        drivers.clear();
        for (const auto [actor, vehicle] : riders.each()) {
            passengers.set(actor, vehicle.boat());
            drivers.set(actor, vehicle.boat() && vehicle.driven && !riders.has<Immobile>(actor));
        }
    }

    void leaveJavaBoats(Query<Read<RowedBoat>, Without<BoatDriver>> left, Change<RowedBoat> rowed) {
        for (const auto [actor, boat] : left.each()) {
            rowed.remove(actor);
        }
    }

    void takeJava1122Oars(Query<Read<JavaVehicle>, Has<BoatDriver>, Maybe<RowedBoat>> drivers,
                          Shared<JavaTerrain> terrain, Change<RowedBoat> rowed) {
        for (const auto [actor, vehicle] : drivers.each()) {
            const auto known = rowedBefore(drivers, actor, vehicle);
            if (known && known->corrections == vehicle.corrections) {
                continue;
            }
            RowedBoat boat = known.value_or(
                RowedBoat{.runtime = vehicle.runtime, .spawn = vehicle.spawn, .velocity = vehicle.velocity});
            boat.corrections = vehicle.corrections;
            place(boat, vehicle);
            boat.medium = SenseBoat(boat.hull(), *terrain->blocks).medium;
            rowed.put(actor, boat);
        }
    }

    void takeJava1201Oars(Query<Read<JavaVehicle>, Has<BoatDriver>, Maybe<RowedBoat>> drivers,
                          Change<RowedBoat> rowed) {
        for (const auto [actor, vehicle] : drivers.each()) {
            RowedBoat boat = rowedBefore(drivers, actor, vehicle)
                                 .value_or(RowedBoat{.runtime = vehicle.runtime, .spawn = vehicle.spawn});
            place(boat, vehicle);
            boat.velocity = vehicle.velocity;
            rowed.put(actor, boat);
        }
    }

    void floatJava1122Boats(Query<ReadWrite<RowedBoat>> boats, Shared<JavaTerrain> terrain) {
        for (const auto [actor, boat] : boats.each()) {
            const auto contact = SenseBoat(boat.hull(), terrain->cells);
            if (entersWater(boat.medium, contact.medium)) {
                const double surface = BoatWaterLevelAbove(boat.hull(), boat.fallSpeed, terrain->cells);
                boat.position.y = surface - kBoatHeight + .101;
                boat.velocity.y = 0;
                boat.medium = BoatMedium::Water;
            } else {
                drift(boat, contact, -double(0.04f));
                boat.medium = contact.medium;
            }
        }
    }

    void pushJava1201Boats(Query<ReadWrite<RowedBoat>> boats, Shared<JavaTerrain> terrain) {
        for (const auto [actor, boat] : boats.each()) {
            const auto water = physics::java1201::TouchFluid(terrain->cells, boat.hull(), 1, 0.014,
                                                             boat.velocity.x, boat.velocity.z, true);
            if (water.touched) {
                boat.velocity.x += water.push.x;
                boat.velocity.y += water.push.y;
                boat.velocity.z += water.push.z;
            }
        }
    }

    void floatJava1201Boats(Query<ReadWrite<RowedBoat>, Read<JavaVehicle>> boats,
                            Shared<JavaTerrain> terrain) {
        for (const auto [actor, boat, vehicle] : boats.each()) {
            const auto contact = sense1201(terrain->cells, boat.hull());
            if (entersWater(boat.medium, contact.medium)) {
                const float surface = surfaceAbove(terrain->cells, boat.hull(), boat.fallSpeed);
                boat.position.y = double(surface - float(kBoatHeight)) + 0.101;
                boat.velocity.y = 0;
                boat.medium = BoatMedium::Water;
            } else {
                drift(boat, contact, vehicle.weightless ? 0.0 : -0.04f);
                boat.medium = contact.medium;
            }
        }
    }

    void rowJavaBoats(Query<ReadWrite<RowedBoat>, Read<JavaVehicle>> boats) {
        for (const auto [actor, boat, vehicle] : boats.each()) {
            const auto& keys = vehicle.steering;
            if (keys.left) {
                boat.turn -= 1.f;
            }
            if (keys.right) {
                boat.turn += 1.f;
            }
            boat.yaw += boat.turn;
            float thrust = 0;
            if (keys.left != keys.right && !keys.forward && !keys.back) {
                thrust += 0.005f;
            }
            if (keys.forward) {
                thrust += 0.04f;
            }
            if (keys.back) {
                thrust -= 0.005f;
            }
            boat.velocity.x += physics::java189::JavaSin(-boat.yaw * 0.017453292f) * thrust;
            boat.velocity.z += physics::java189::JavaCos(boat.yaw * 0.017453292f) * thrust;
        }
    }

    void moveJava1122Boats(Query<ReadWrite<RowedBoat>, Read<physics::State>, ReadWrite<BorderSide>> boats,
                           Shared<JavaTerrain> terrain) {
        using namespace physics::java189;
        for (const auto [actor, boat, state, side] : boats.each()) {
            auto& speed = boat.velocity;
            const auto hull = boat.hull();
            const auto path = Expand(hull, speed.x, speed.y, speed.z);
            const auto moved =
                Slide(hull, speed.x, speed.y, speed.z, Collision(terrain->around(state, side), path, true));
            boat.position = {(moved.box.x0 + moved.box.x1) * .5, moved.box.y0,
                             (moved.box.z0 + moved.box.z1) * .5};
            boat.fallSpeed = speed.y;
            boat.onGround = speed.y < 0 && speed.y != moved.y;
            speed.x = speed.x != moved.x ? 0 : speed.x;
            speed.y = speed.y != moved.y ? 0 : speed.y;
            speed.z = speed.z != moved.z ? 0 : speed.z;
        }
    }

    void moveJava1201Boats(Query<ReadWrite<RowedBoat>> boats, Shared<JavaTerrain> terrain) {
        for (const auto [actor, boat] : boats.each()) {
            auto& speed = boat.velocity;
            BorderSide side;
            const auto world = terrain->around(boat.position.x, boat.position.z, side);
            const auto moved = physics::java1201::Sweep(world, boat.hull(), speed.x, speed.y, speed.z);
            if (moved.x * moved.x + moved.z * moved.z + moved.y * moved.y > 1e-7) {
                boat.position += glm::dvec3{moved.x, moved.y, moved.z};
            }
            boat.fallSpeed = speed.y;
            boat.onGround = speed.y < 0 && speed.y != moved.y;
            speed.x = std::abs(speed.x - moved.x) >= 1e-5f ? 0 : speed.x;
            speed.y = speed.y != moved.y ? 0 : speed.y;
            speed.z = std::abs(speed.z - moved.z) >= 1e-5f ? 0 : speed.z;
        }
    }

    void dropLostJava1201Boats(Query<Read<RowedBoat>> boats, Change<RowedBoat> rowed) {
        for (const auto [actor, boat] : boats.each()) {
            const auto& at = boat.position;
            if (!java::ValidPositionLook({{at.x, at.y, at.z}, boat.yaw, boat.pitch})) {
                rowed.remove(actor);
            }
        }
    }

    void reportJavaBoats(Query<Read<RowedBoat>, Read<JavaVehicle>> boats, Change<VehicleMove> moves) {
        for (const auto [actor, boat, vehicle] : boats.each()) {
            moves.put(actor, {.position = boat.position,
                              .velocity = boat.velocity,
                              .yaw = boat.yaw,
                              .pitch = boat.pitch,
                              .onGround = boat.onGround,
                              .paddles = vehicle.steering.paddles()});
        }
    }
}
