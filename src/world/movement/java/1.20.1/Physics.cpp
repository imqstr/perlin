#include "world/movement/java/1.20.1/Physics.hpp"
#include "util/java/1.20.1/Java1201Traits.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::physics::java1201 {
    namespace {
        void ResolvePlayerShape(BlockShape& shape, int y, const State& player, bool descending,
                                bool leatherBoots) {
            const bool above = player.y > y + 1.0 - 1e-5f;
            if (shape.powderSnow) {
                if (player.fallDistance > 2.5f)
                    shape.boxes = {{0, 0, 0, 1, 0.9f, 1}};
                else if (leatherBoots && above && !descending)
                    shape.boxes = {{0, 0, 0, 1, 1, 1}};
                else
                    shape.boxes.clear();
            } else if (shape.scaffoldingStability >= 0 && (!above || descending)) {
                if (shape.scaffoldingStability > 0 && player.y > y - 1e-5f)
                    shape.boxes = {{0, 0, 0, 1, 0.125, 1}};
                else
                    shape.boxes.clear();
            }
        }

        // Some shapes extend past the cell that owns them, including piston rods and fences.
        // Query one more cell on every face and retain only intersecting boxes.
        bool Gather(const World& world, const Box& region, std::vector<Box>* obstacles = nullptr) {
            if (const auto* entities = world.CollisionEntityBoxes()) {
                for (const auto& entity : *entities) {
                    if (!java189::Intersects(region, entity))
                        continue;

                    if (!obstacles)
                        return true;

                    obstacles->push_back(entity);
                }
            }

            const int minX = java189::Floor(region.x0 - kShapeEpsilon) - 1;
            const int minY = std::max(-64, java189::Floor(region.y0 - kShapeEpsilon) - 1);
            const int minZ = java189::Floor(region.z0 - kShapeEpsilon) - 1;
            const int maxX = java189::Floor(region.x1 + kShapeEpsilon) + 1;
            const int maxY = std::min(319, java189::Floor(region.y1 + kShapeEpsilon) + 1);
            const int maxZ = java189::Floor(region.z1 + kShapeEpsilon) + 1;

            for (int z = minZ; z <= maxZ; ++z) {
                for (int y = minY; y <= maxY; ++y) {
                    for (int x = minX; x <= maxX; ++x) {
                        if (!world.CollisionColumnPresent(x, z))
                            continue;

                        const auto shape = world.CollisionQuery(x, y, z);
                        if (shape.Empty())
                            continue;

                        const auto offset = shape.OffsetAt(x, y, z);
                        for (const auto& box : shape.boxes) {
                            const auto obstacle =
                                box.Offset(x + double(offset.x), y + double(offset.y), z + double(offset.z));
                            if (!java189::Intersects(region, obstacle))
                                continue;

                            if (!obstacles)
                                return true;

                            obstacles->push_back(obstacle);
                        }
                    }
                }
            }

            return obstacles && !obstacles->empty();
        }

        double HorizontalDistanceSquared(const SweepResult& result) {
            return result.x * result.x + result.z * result.z;
        }

        double ClipAxis(const std::vector<Box>& obstacles, const Box& body, double distance, int axis) {
            const double lower[] = {body.x0, body.y0, body.z0};
            const double upper[] = {body.x1, body.y1, body.z1};
            const int first = (axis + 1) % 3;
            const int second = (axis + 2) % 3;

            for (const auto& obstacle : obstacles) {
                if (std::abs(distance) < kShapeEpsilon)
                    return 0;

                const double start[] = {obstacle.x0, obstacle.y0, obstacle.z0};
                const double end[] = {obstacle.x1, obstacle.y1, obstacle.z1};

                // The reference locates the occupied cells just inside each face.
                // A grazing overlap on either transverse axis can be below this tolerance.
                if (upper[first] - kShapeEpsilon < start[first] ||
                    lower[first] + kShapeEpsilon >= end[first] ||
                    upper[second] - kShapeEpsilon < start[second] ||
                    lower[second] + kShapeEpsilon >= end[second])
                    continue;

                if (distance > 0 && upper[axis] - kShapeEpsilon < start[axis]) {
                    const double gap = start[axis] - upper[axis];
                    if (gap >= -kShapeEpsilon)
                        distance = std::min(distance, gap);
                } else if (distance < 0 && lower[axis] + kShapeEpsilon >= end[axis]) {
                    const double gap = end[axis] - lower[axis];
                    if (gap <= kShapeEpsilon)
                        distance = std::max(distance, gap);
                }
            }

            return distance;
        }

        java189::Flow Unit(java189::Flow flow) {
            const double length = std::sqrt(flow.x * flow.x + flow.y * flow.y + flow.z * flow.z);
            if (length < 1e-4)
                return {};

            return {flow.x / length, flow.y / length, flow.z / length};
        }

        java189::Flow FlowAt(const World& world, int x, int y, int z, const BlockShape& liquid) {
            constexpr int directions[][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            bool fallingWall = false;
            java189::Flow current;

            for (const auto& [dx, dz] : directions) {
                const auto neighbor = world.Query(x + dx, y, z + dz);
                if (liquid.fluidDepth >= 8) {
                    const auto above = world.Query(x + dx, y + 1, z + dz);
                    fallingWall |= (neighbor.javaNormalCube && !neighbor.javaIceMaterial) ||
                                   (above.javaNormalCube && !above.javaIceMaterial);
                }

                float difference = 0;
                if (neighbor.fluid == liquid.fluid) {
                    difference = liquid.fluidLevel - neighbor.fluidLevel;
                } else if (!neighbor.fluid && !neighbor.javaMaterialSolid) {
                    const auto below = world.Query(x + dx, y - 1, z + dz);
                    if (below.fluid == liquid.fluid)
                        difference = liquid.fluidLevel - (below.fluidLevel - 8.f / 9.f);
                }

                current.x += dx * difference;
                current.z += dz * difference;
            }

            if (fallingWall) {
                current = Unit(current);
                current.y = -6;
            }

            return Unit(current);
        }

    }

    BlockShape PlayerWorld::Query(int x, int y, int z) const {
        return source.Query(x, y, z);
    }

    BlockShape PlayerWorld::CollisionQuery(int x, int y, int z) const {
        auto shape = source.CollisionQuery(x, y, z);
        ResolvePlayerShape(shape, y, player, descending, leatherBoots);
        return shape;
    }

    bool PlayerWorld::CollisionColumnPresent(int x, int z) const {
        return source.CollisionColumnPresent(x, z);
    }

    bool PlayerWorld::CollisionChunkReady(int x, int z) const {
        return source.CollisionChunkReady(x, z);
    }

    const std::vector<Box>* PlayerWorld::CollisionEntityBoxes() const {
        return source.CollisionEntityBoxes();
    }

    bool Blocked(const World& world, const Box& region) {
        return Gather(world, region);
    }

    bool FitsPose(const World& world, const Box& body, float height) {
        const Box probe{
            body.x0 + kShapeEpsilon, body.y0 + kShapeEpsilon,          body.z0 + kShapeEpsilon,
            body.x1 - kShapeEpsilon, body.y0 + height - kShapeEpsilon, body.z1 - kShapeEpsilon,
        };
        return !Gather(world, probe);
    }

    BlockShape Support(const State& state, const World& world) {
        return world.Query(java189::Floor(state.x), java189::Floor(state.y - 0.500001f),
                           java189::Floor(state.z));
    }

    FluidContact TouchFluid(const World& world, const Box& body, uint8_t fluid, double strength, double vx,
                            double vz, bool normalize) {
        const auto minX = java189::Floor(body.x0 + 0.001);
        const auto minY = java189::Floor(body.y0 + 0.001);
        const auto minZ = java189::Floor(body.z0 + 0.001);
        const auto maxX = java189::Floor(body.x1 - 0.001);
        const auto maxY = java189::Floor(body.y1 - 0.001);
        const auto maxZ = java189::Floor(body.z1 - 0.001);

        java189::Flow current;
        int samples = 0;
        double depth = 0;

        for (int x = minX; x <= maxX; ++x) {
            for (int y = minY; y <= maxY; ++y) {
                for (int z = minZ; z <= maxZ; ++z) {
                    const auto block = world.Query(x, y, z);
                    if (block.fluid != fluid)
                        continue;

                    const bool submerged = world.Query(x, y + 1, z).fluid == fluid;
                    const double surface = double(y) + (submerged ? 1.f : block.fluidLevel);
                    if (surface < body.y0 + 0.001)
                        continue;

                    depth = std::max(depth, surface - body.y0 - 0.001);
                    const auto flow = FlowAt(world, x, y, z, block);
                    const double scale = depth < 0.4 ? depth : 1.0;
                    current.x += flow.x * scale;
                    current.y += flow.y * scale;
                    current.z += flow.z * scale;
                    ++samples;
                }
            }
        }

        if (!samples)
            return {};

        const double average = 1.0 / samples;
        current.x *= average;
        current.y *= average;
        current.z *= average;
        if (normalize)
            current = Unit(current);

        current.x *= strength;
        current.y *= strength;
        current.z *= strength;
        constexpr double minimum = 0.0045000000000000005;
        const double length =
            std::sqrt(current.x * current.x + current.y * current.y + current.z * current.z);
        if (std::abs(vx) < 0.003 && std::abs(vz) < 0.003 && length < minimum) {
            current = Unit(current);
            current.x *= minimum;
            current.y *= minimum;
            current.z *= minimum;
        }

        return {true, depth, current};
    }

    namespace {
        std::vector<Box> ShapeBoxes(const java::v763::BlockTraits& block, java::v763::ShapeSlice slice, int x,
                                    int z) {
            const auto [dx, dy, dz] = java::v763::BlockOffset(block, x, z);
            const auto boxes = java::v763::Boxes(slice);
            std::vector<Box> result;
            result.reserve(boxes.size());

            for (const auto& box : boxes) {
                result.push_back(
                    {box[0] + dx, box[1] + dy, box[2] + dz, box[3] + dx, box[4] + dy, box[5] + dz});
            }

            return result;
        }
    }

    SweepResult Sweep(const World& world, Box body, double x, double y, double z) {
        std::vector<Box> obstacles;
        Gather(world, body.Expand(x, y, z), &obstacles);

        y = ClipAxis(obstacles, body, y, 1);
        body = body.Offset(0, y, 0);

        // The dominant horizontal component moves first. Ties resolve along X.
        if (std::abs(x) < std::abs(z)) {
            z = ClipAxis(obstacles, body, z, 2);
            body = body.Offset(0, 0, z);
            x = ClipAxis(obstacles, body, x, 0);
            body = body.Offset(x, 0, 0);
        } else {
            x = ClipAxis(obstacles, body, x, 0);
            body = body.Offset(x, 0, 0);
            z = ClipAxis(obstacles, body, z, 2);
            body = body.Offset(0, 0, z);
        }

        return {body, x, y, z};
    }

    BlockShape Collision(uint16_t state, int x, int z) {
        using java::v763::Contact;
        BlockShape shape;
        const auto* block = java::v763::Properties(state);
        if (!block)
            return shape;

        shape.boxes = ShapeBoxes(*block, block->collision, x, z);
        shape.friction = block->friction;
        shape.speedFactor = block->speed;
        shape.fluid = block->fluid;
        shape.fluidLevel = block->fluidHeight;
        shape.fluidDepth = block->depth;
        shape.javaNormalCube = block->full;
        shape.javaSuffocates = java::v763::Suffocates(state);
        shape.javaMaterialSolid = block->solid;
        shape.javaFenceSupport = block->contact == Contact::Fence;
        shape.javaIceMaterial = block->contact == Contact::Ice;
        shape.javaLilyPad = block->contact == Contact::LilyPad;
        shape.isAir = block->contact == Contact::Air;
        // Only a suspended bottom section provides the low platform while descending.
        if (block->contact == Contact::Scaffolding || block->contact == Contact::ScaffoldingBase)
            shape.scaffoldingStability = block->contact == Contact::ScaffoldingBase ? 1 : 0;

        shape.climbable = block->contact == Contact::Climbable || shape.scaffoldingStability >= 0;
        shape.web = block->contact == Contact::Web;
        shape.honey = block->contact == Contact::Honey;
        shape.powderSnow = block->contact == Contact::PowderSnow;
        shape.berryBush = block->contact == Contact::BerryBush;

        switch (block->contact) {
        case Contact::Slime:
            shape.surface = 1;
            break;
        case Contact::SoulSand:
            shape.surface = 4;
            break;
        case Contact::Bed:
            shape.surface = 2;
            break;
        case Contact::BubbleUp:
            shape.bubbleColumn = 1;
            break;
        case Contact::BubbleDown:
            shape.bubbleColumn = -1;
            break;
        default:
            break;
        }

        return shape;
    }

    std::vector<Box> Selection(uint16_t state, int x, int z) {
        const auto* block = java::v763::Properties(state);
        if (!block)
            return {};

        return ShapeBoxes(*block, block->outline, x, z);
    }

    bool OverlapsBlock(const State& player, uint16_t wireState, int x, int y, int z, bool descending,
                       bool leatherBoots) {
        auto shape = Collision(wireState, x, z);
        ResolvePlayerShape(shape, y, player, descending, leatherBoots);
        const auto body = java189::Body(player);

        for (const auto& local : shape.boxes) {
            const auto box = local.Offset(x, y, z);
            if (body.x1 > box.x0 + kShapeEpsilon && body.x0 < box.x1 - kShapeEpsilon &&
                body.y1 > box.y0 + kShapeEpsilon && body.y0 < box.y1 - kShapeEpsilon &&
                body.z1 > box.z0 + kShapeEpsilon && body.z0 < box.z1 - kShapeEpsilon)
                return true;
        }

        return false;
    }

    bool Underwater(const State& state, const World& world) {
        const float eyeHeight = state.collisionHeight == 0.6f   ? 0.4f
                                : state.collisionHeight == 1.5f ? 1.27f
                                                                : 1.62f;
        const double eye = state.y + eyeHeight - 0.1111111119389534;
        const int x = java189::Floor(state.x);
        const int y = java189::Floor(eye);
        const int z = java189::Floor(state.z);
        const auto fluid = world.Query(x, y, z);
        return fluid.fluid == 1 && (world.Query(x, y + 1, z).fluid == 1 || eye < y + fluid.fluidLevel);
    }

    Passenger PassengerFor(std::string_view type, bool baby, bool marker) {
        if (type.starts_with("minecraft:"))
            type.remove_prefix(10);

        static constexpr std::string_view animals[] = {
            "axolotl", "bee",          "camel",  "cat",    "chicken",        "cow",
            "donkey",  "fox",          "frog",   "goat",   "hoglin",         "horse",
            "llama",   "mooshroom",    "mule",   "ocelot", "panda",          "parrot",
            "pig",     "polar_bear",   "rabbit", "sheep",  "skeleton_horse", "sniffer",
            "strider", "trader_llama", "turtle", "wolf",   "zombie_horse",
        };

        if (std::ranges::find(animals, type) != std::end(animals))
            return {0.14, true};
        if (type == "player")
            return {-0.35};
        if (type == "shulker")
            return {0, false, true};
        if (type == "armor_stand")
            return {marker ? 0.0 : double(0.1f)};
        if (type == "allay" || type == "vex")
            return {0.4};
        if (type == "silverfish" || type == "endermite")
            return {0.1};
        if (type == "skeleton" || type == "stray" || type == "wither_skeleton")
            return {-0.6};
        if (type == "zombie" || type == "zombie_villager" || type == "drowned" || type == "husk")
            return {baby ? 0.0 : -0.45};
        if (type == "piglin" || type == "piglin_brute" || type == "zombified_piglin")
            return {baby ? -0.05 : -0.45};
        if (type == "pillager" || type == "witch" || type == "vindicator" || type == "ravager" ||
            type == "evoker" || type == "illusioner")
            return {-0.45};

        return {};
    }

    std::array<float, 2> PaddleAngles(float phase, float partialTick, bool right) {
        constexpr float step = 0.3926991f;
        const float previous = phase - step;
        const float time = phase == 0 ? 0 : previous + (phase - previous) * std::clamp(partialTick, 0.f, 1.f);
        const float pitch =
            -1.0471976f + (-0.2617994f + 1.0471976f) * ((java189::JavaSin(-time) + 1.f) / 2.f);
        const float yaw = -0.7853982f + 1.5707964f * ((java189::JavaSin(1.f - time) + 1.f) / 2.f);
        return {pitch, right ? 3.1415927f - yaw : yaw};
    }

    std::array<double, 3> BoatSeat(float yaw, bool chest, bool bamboo, bool multiple, bool driver,
                                   Passenger rider) {
        float distance = multiple ? (driver ? 0.2f : -0.6f) : (chest ? 0.15f : 0.0f);
        if (multiple && rider.animal)
            distance += 0.2f;

        const float angle = -yaw * 0.017453292f - 1.5707964f;
        const float height =
            rider.shulker ? 0.1875f : static_cast<float>((bamboo ? 0.25 : -0.1) + rider.offset);
        return {double(distance) * java189::JavaCos(angle), height,
                -double(distance) * java189::JavaSin(angle)};
    }

    float BoatRiderYaw(float riderYaw, float boatYaw) {
        float difference = std::fmod(riderYaw - boatYaw, 360.f);
        if (difference >= 180.f)
            difference -= 360.f;

        if (difference < -180.f)
            difference += 360.f;

        return riderYaw + std::clamp(difference, -105.f, 105.f) - difference;
    }

    namespace {
        constexpr double boatRadius = 1.375 / 2;
        constexpr float boatHeight = 0.5625f;

        struct BoatContact {
            BoatMedium medium = BoatMedium::Air;
            double surface = 0;
            float friction = 0;
        };

        Box BoatHull(const State& boat) {
            return {boat.x - boatRadius, boat.y,
                    boat.z - boatRadius, boat.x + boatRadius,
                    boat.y + boatHeight, boat.z + boatRadius};
        }

        float WaterHeight(const World& world, const BlockShape& block, int x, int y, int z) {
            if (block.fluid != 1)
                return 0;

            return world.Query(x, y + 1, z).fluid == 1 ? 1.f : block.fluidLevel;
        }

        BoatContact BoatWater(const World& world, const Box& hull, bool top) {
            const double level = top ? hull.y1 : hull.y0;
            const double limit = level + 0.001;
            BoatContact contact;
            contact.surface = level;

            for (int x = java189::Floor(hull.x0); x < std::ceil(hull.x1); ++x) {
                for (int y = java189::Floor(level); y < std::ceil(limit); ++y) {
                    for (int z = java189::Floor(hull.z0); z < std::ceil(hull.z1); ++z) {
                        const auto block = world.Query(x, y, z);
                        if (block.fluid != 1)
                            continue;

                        // The client adds the cell coordinate in single precision.
                        const float water = float(y) + WaterHeight(world, block, x, y, z);
                        if (top) {
                            if (water <= limit)
                                continue;

                            if (block.fluidDepth != 0)
                                return {BoatMedium::Flowing, hull.y1};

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

        BoatContact SenseBoat(const World& world, const Box& hull) {
            const auto upper = BoatWater(world, hull, true);
            if (upper.medium != BoatMedium::Air)
                return upper;

            const auto lower = BoatWater(world, hull, false);
            if (lower.medium != BoatMedium::Air)
                return lower;

            const Box floor{hull.x0, hull.y0 - 0.001, hull.z0, hull.x1, hull.y0, hull.z1};
            float friction = 0;
            int contacts = 0;
            for (int x = java189::Floor(floor.x0) - 1; x <= std::ceil(floor.x1); ++x) {
                for (int z = java189::Floor(floor.z0) - 1; z <= std::ceil(floor.z1); ++z) {
                    for (int y = java189::Floor(floor.y0) - 1; y <= std::ceil(floor.y1); ++y) {
                        const auto block = world.Query(x, y, z);
                        if (block.javaLilyPad)
                            continue;

                        for (const auto& box : block.boxes) {
                            if (java189::Intersects(floor, box.Offset(x, y, z))) {
                                friction += block.friction;
                                ++contacts;
                                break;
                            }
                        }
                    }
                }
            }

            if (contacts && friction > 0)
                return {BoatMedium::Land, 0, friction / contacts};

            return {};
        }

        float EntrySurface(const World& world, const Box& hull, double previousVerticalSpeed) {
            const int end = static_cast<int>(std::ceil(hull.y1 - previousVerticalSpeed));
            for (int y = java189::Floor(hull.y1); y < end; ++y) {
                float height = 0;
                for (int x = java189::Floor(hull.x0); x < std::ceil(hull.x1) && height < 1.f; ++x) {
                    for (int z = java189::Floor(hull.z0); z < std::ceil(hull.z1); ++z) {
                        const auto block = world.Query(x, y, z);
                        height = std::max(height, WaterHeight(world, block, x, y, z));
                        if (height == 1.f)
                            break;
                    }
                }

                if (height < 1.f)
                    return float(y) + height;
            }

            return float(end + 1);
        }

        void FloatBoat(State& boat, BoatMotion& motion, const BoatContact& contact, bool noGravity) {
            float drag = 0.9f;
            double gravity = noGravity ? 0.0 : -0.04f;
            double buoyancy = 0;

            switch (contact.medium) {
            case BoatMedium::Water:
                buoyancy = (contact.surface - boat.y) / boatHeight;
                break;
            case BoatMedium::Flowing:
                gravity = -0.0007;
                break;
            case BoatMedium::Submerged:
                drag = 0.45f;
                buoyancy = 0.01f;
                break;
            case BoatMedium::Land:
                drag = contact.friction;
                break;
            case BoatMedium::Air:
            case BoatMedium::Unknown:
                break;
            }

            boat.vx *= drag;
            boat.vz *= drag;
            boat.vy += gravity;
            motion.turn *= drag;
            if (buoyancy > 0)
                boat.vy = (boat.vy + buoyancy * 0.06153846016296973) * 0.75;
        }

        void Row(State& boat, BoatMotion& motion, const BoatControls& input) {
            if (input.left)
                motion.turn -= 1.f;

            if (input.right)
                motion.turn += 1.f;

            boat.yaw += motion.turn;

            float thrust = 0;
            if (input.left != input.right && !input.forward && !input.back)
                thrust += 0.005f;

            if (input.forward)
                thrust += 0.04f;

            if (input.back)
                thrust -= 0.005f;

            boat.vx += java189::JavaSin(-boat.yaw * 0.017453292f) * thrust;
            boat.vz += java189::JavaCos(boat.yaw * 0.017453292f) * thrust;
        }
    }

    std::array<bool, 2> BoatControls::Paddles() const {
        return {forward || (right && !left), forward || (left && !right)};
    }

    void TickBoat(State& boat, BoatMotion& motion, const World& world, const BoatControls& input) {
        boat.box = BoatHull(boat);
        boat.hasBox = true;
        const auto contact = SenseBoat(world, boat.box);
        const auto previous = motion.medium;
        motion.medium = contact.medium;

        if (const auto water = TouchFluid(world, boat.box, 1, 0.014, boat.vx, boat.vz, true); water.touched) {
            boat.vx += water.push.x;
            boat.vy += water.push.y;
            boat.vz += water.push.z;
        }
        if (previous == BoatMedium::Air && contact.medium != BoatMedium::Air &&
            contact.medium != BoatMedium::Land) {
            const float surface = EntrySurface(world, boat.box, motion.previousVerticalSpeed);
            boat.y = double(surface - boatHeight) + 0.101;
            boat.vy = 0;
            boat.box = BoatHull(boat);
            motion.medium = BoatMedium::Water;
        } else {
            FloatBoat(boat, motion, contact, input.noGravity);
        }

        Row(boat, motion, input);
        motion.previousVerticalSpeed = boat.vy;

        const auto travel = Sweep(world, boat.box, boat.vx, boat.vy, boat.vz);
        if (HorizontalDistanceSquared(travel) + travel.y * travel.y > 1e-7) {
            boat.x += travel.x;
            boat.y += travel.y;
            boat.z += travel.z;
            boat.box = BoatHull(boat);
        }

        boat.onGround = boat.vy < 0 && boat.vy != travel.y;
        if (std::abs(boat.vx - travel.x) >= 1e-5f)
            boat.vx = 0;

        if (boat.vy != travel.y)
            boat.vy = 0;

        if (std::abs(boat.vz - travel.z) >= 1e-5f)
            boat.vz = 0;
    }

    AttackResult PredictAttack(const State& state, const AttackInput& input, std::string_view target) {
        // Most living targets report an unsuccessful hit on the client. A remote
        // player explicitly accepts it. Hanging entities consume the interaction
        // before the ordinary attack path runs.
        constexpr std::string_view objects[] = {
            "minecraft:boat",
            "minecraft:chest_boat",
            "minecraft:minecart",
            "minecraft:chest_minecart",
            "minecraft:command_block_minecart",
            "minecraft:furnace_minecart",
            "minecraft:hopper_minecart",
            "minecraft:spawner_minecart",
            "minecraft:tnt_minecart",
            "minecraft:end_crystal",
            "minecraft:fireball",
            "minecraft:shulker_bullet",
        };

        const bool player = target == "minecraft:player";
        if (!player && std::ranges::find(objects, target) == std::end(objects))
            return {};

        AttackResult result;
        result.accepted = true;
        result.knockback = input.knockback + int(input.sprinting && input.charged);
        if (!input.charged || input.sprinting)
            return result;

        result.critical = player && state.fallDistance > 0 && !state.onGround && !state.onClimbable &&
                          !state.inWater && !input.blind && !input.riding;
        // Player.attack: the sweep (flag3) requires that the hit was not a critical (flag2).
        result.sweep = !result.critical && input.sword && state.onGround && input.walked < input.speed;
        return result;
    }

    Velocity LivingKnockback(Velocity motion, bool onGround, double resistance, double strength, double x,
                             double z) {
        strength *= 1.0 - resistance;
        if (strength <= 0)
            return motion;

        const double length = std::sqrt(x * x + z * z);
        const double dx = length < 1e-4 ? 0 : x / length;
        const double dz = length < 1e-4 ? 0 : z / length;
        motion[0] = motion[0] / 2 - dx * strength;
        motion[2] = motion[2] / 2 - dz * strength;
        if (onGround)
            motion[1] = std::min(0.4, motion[1] / 2 + strength);

        return motion;
    }

    Velocity ObjectKnockback(Velocity motion, int level, float yaw) {
        const float angle = yaw * 0.017453292f;
        motion[0] -= java189::JavaSin(angle) * level * 0.5f;
        motion[1] += 0.1;
        motion[2] += java189::JavaCos(angle) * level * 0.5f;
        return motion;
    }

    bool WithinSweep(const State& player, const Box& primary, const Box& candidate) {
        const Box reach{primary.x0 - 1, primary.y0 - 0.25, primary.z0 - 1,
                        primary.x1 + 1, primary.y1 + 0.25, primary.z1 + 1};
        if (!java189::Intersects(reach, candidate))
            return false;

        const double dx = (candidate.x0 + candidate.x1) / 2 - player.x;
        const double dy = candidate.y0 - player.y;
        const double dz = (candidate.z0 + candidate.z1) / 2 - player.z;
        return dx * dx + dy * dy + dz * dz < 9;
    }

    float AttackStrength(uint64_t ticks, double speed, float partial) {
        if (speed <= 0.0)
            return 0.0f;

        const float delay = static_cast<float>(1.0 / speed * 20.0);
        return std::clamp((static_cast<float>(ticks) + partial) / delay, 0.0f, 1.0f);
    }
}
