#pragma once
#include <cstdint>
#include "world/movement/LiquidWall.hpp"
#include "world/movement/Collision.hpp"
#include "world/movement/Landing.hpp"
#include "world/movement/WorldCollision.hpp"
#include "world/movement/BlockOffset.hpp"
#include "world/movement/Scaffolding.hpp"

#include <vector>

namespace perlin::physics {
    constexpr double kTickSeconds = 0.05;
    constexpr double kWidth = 0.6;
    constexpr double kStandHeight = 1.8;
    constexpr double kSneakHeight = 1.49;
    constexpr double kCrawlHeight = 0.6;

    constexpr double kCrawlEye = 0.4;
    constexpr double kStandEye = 1.62001f;

    constexpr double kSneakEye = 1.62001f - 0.35f;
    constexpr double kSleepEye = 0.2;
    constexpr double kStepHeight = 0.5625;
    constexpr double kGravity = 0.08;
    constexpr double kAirDrag = 0.98;
    constexpr double kJumpVelocity = 0.42;
    constexpr double kSprintJumpBoost = 0.2;
    constexpr double kDefaultSlipperiness = 0.6;

    struct Box {
        double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;

        Box Offset(double dx, double dy, double dz) const {
            return {x0 + dx, y0 + dy, z0 + dz, x1 + dx, y1 + dy, z1 + dz};
        }
        Box Expand(double dx, double dy, double dz) const;
        Box Inflate(double d) const {
            return {x0 - d, y0 - d, z0 - d, x1 + d, y1 + d, z1 + d};
        }
        bool Intersects(const Box& o) const;
    };

    struct BlockShape {
        std::vector<Box> boxes;
        std::optional<bds::BlockRandomOffset> randomOffset;
        uint64_t jumpProperties = 0;
        float friction = 0.6f;
        uint8_t surface = 0;
        uint8_t fluid = 0;
        float fluidLevel = 0.0f;
        uint8_t fluidDepth = 255;
        bool climbable = false;
        bool web = false;
        bool powderSnow = false;
        bool berryBush = false;
        bool honey = false;
        float speedFactor = 1.0f;
        bool isAir = true;
        int8_t bubbleColumn = 0;
        int8_t scaffoldingStability = -1;

        bool portal = false;
        // Java 1.8.9 normal-cube and material predicates are not collision-box tests.
        bool javaNormalCube = false;
        bool javaMaterialSolid = false;
        bool javaFenceSupport = false;
        bool javaIceMaterial = false;
        bool javaBedBounce = false;
        bool javaLilyPad = false;
        bool javaSuffocates = false;
        std::optional<LiquidWall> liquidWall;
        bool Empty() const {
            return boxes.empty();
        }
        LiquidWall WallForLiquid() const {
            const bool solid = !Empty() && !climbable && !web;
            return liquidWall.value_or(solid ? kFullLiquidWall : kNoLiquidWall);
        }
        bds::Float3 OffsetAt(int x, int y, int z) const {
            return randomOffset ? bds::GenerateBlockOffset(*randomOffset, {x, y, z}) : bds::Float3{};
        }
    };

    class World {
    public:
        virtual ~World() = default;
        virtual BlockShape Query(int x, int y, int z) const = 0;
        virtual bds::ScaffoldingCell ClimberCell(int x, int y, int z) const;
        virtual bool CollisionChunkReady(int x, int z) const {
            return true;
        }
        virtual bool CollisionColumnPresent(int x, int z) const {
            return CollisionChunkReady(x >> 4, z >> 4);
        }
        virtual bds::TerrainHeightLimits CollisionHeightLimits() const {
            return {};
        }
        virtual bool InsideRegionReady(const bds::CollisionBox& bounds) const;

        virtual BlockShape CollisionQuery(int x, int y, int z) const {
            return Query(x, y, z);
        }
        virtual const std::vector<Box>* CollisionEntityBoxes() const {
            return nullptr;
        }
    };

    struct Attributes {
        // The older rounding of the server software that recorded some of our traces.
        bool currentMovementMath = true;
        float speed = 0.1f;
        std::optional<float> airDrag;
        std::optional<float> jumpHeight;
        float maxAutoStep = static_cast<float>(kStepHeight);
        int waterWalkSpeedEnchant = 0;
        bool soulSpeed = false;
        std::optional<float> underwaterSpeed = 0.02f;

        float lavaSpeed = 0.02f;

        std::optional<float> airSpeed;
    };

    struct State {
        double x = 0, y = 0, z = 0;
        double vx = 0, vy = 0, vz = 0;
        float yaw = 0;
        bool onGround = false;
        bool horizontalCollision = false;

        bool horizontalCollisionX = false;
        bool horizontalCollisionZ = false;
        bool verticalCollision = false;
        bool collision = false;
        bool inWater = false;
        bool inLava = false;
        bool onClimbable = false;
        bool crawling = false;
        bool swimming = false;
        bool gliding = false;

        bool spinAttack = false;
        float collisionHeight = static_cast<float>(kStandHeight);

        float fallDistance = 0;

        Box box;
        bool hasBox = false;

        bool HorizontalPose() const {
            return crawling || swimming || gliding || spinAttack;
        }
        double Height(bool sneaking) const {
            if (bodySize)
                return (*bodySize)[1];
            return HorizontalPose() ? kCrawlHeight : sneaking ? kSneakHeight : kStandHeight;
        }

        // The width and height of a mob, or those that the server gave the player.
        std::optional<std::array<float, 2>> bodySize;
    };

    inline bds::Float3 PositionOf(const State& state) {
        return {static_cast<float>(state.x), static_cast<float>(state.y), static_cast<float>(state.z)};
    }
    inline bds::Float3 VelocityOf(const State& state) {
        return {static_cast<float>(state.vx), static_cast<float>(state.vy), static_cast<float>(state.vz)};
    }
    inline void SetVelocity(State& state, bds::Float3 velocity) {
        state.vx = velocity.x;
        state.vy = velocity.y;
        state.vz = velocity.z;
    }

    Box BoundingBox(const State& state, bool sneaking);
    bool PoseFits(const State& state, const World& world, double height);
    BlockShape FeetBlock(const State& state, const World& world);

    constexpr uint32_t kWaterMaterial = 5, kLavaMaterial = 6;
    constexpr uint32_t FluidMaterial(const BlockShape& block) {
        return block.fluid == 1 ? kWaterMaterial : block.fluid == 2 ? kLavaMaterial : 0u;
    }
    // The fluid that the body is in, or 0.
    uint32_t FluidAround(const World& world, const Box& body);
    bool TouchesFluid(const World& world, const Box& box, uint32_t material);

    struct MoveVector {
        float forward = 0, strafe = 0;
    };

    MoveVector ProcessMoveInput(float forward, float strafe, bool sneaking, bool inWater,
                                float itemUseModifier = 1.0f, float sneakScale = 0.3f);

    struct AttributeModifierValue {
        float amount = 0;
        int32_t operation = 0, operand = 0;
    };

    float ClampAttribute(float value, float min, float max,
                         const std::vector<AttributeModifierValue>& modifiers);

    float RecalculateAttribute(const std::array<float, 3>& base,
                               const std::vector<AttributeModifierValue>& modifiers, float current,
                               std::array<float, 2>& limits);

    struct BoxMove {
        float x = 0, y = 0, z = 0;
        float vx = 0, vy = 0, vz = 0;
        bool onGround = false, horizontalCollision = false, verticalCollision = false;
    };

    BoxMove MoveBox(const World& world, const Box& start, float dx, float dy, float dz, bool wasOnGround,
                    bds::RecoveryState& recovery);
}
