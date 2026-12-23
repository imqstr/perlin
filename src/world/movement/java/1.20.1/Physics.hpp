#pragma once

#include "world/movement/java/1.8.9/Physics.hpp"

namespace perlin::physics::java1201 {
    constexpr double kShapeEpsilon = 1e-7;

    // Scaffolding and powder snow have other collision boxes for each player.
    class PlayerWorld final : public World {
    public:
        PlayerWorld(const World& source, const State& player, bool descending, bool leatherBoots)
            : source(source), player(player), descending(descending), leatherBoots(leatherBoots) {}
        BlockShape Query(int x, int y, int z) const override;
        BlockShape CollisionQuery(int x, int y, int z) const override;
        bool CollisionColumnPresent(int x, int z) const override;
        bool CollisionChunkReady(int x, int z) const override;
        const std::vector<Box>* CollisionEntityBoxes() const override;

    private:
        const World& source;
        const State& player;
        bool descending;
        bool leatherBoots;
    };

    bool Blocked(const World& world, const Box& region);
    bool FitsPose(const World& world, const Box& body, float height);

    BlockShape Support(const State& state, const World& world);

    struct FluidContact {
        bool touched = false;
        double depth = 0;
        java189::Flow push;
    };

    FluidContact TouchFluid(const World& world, const Box& body, uint8_t fluid, double strength, double vx,
                            double vz, bool normalize = false);

    struct SweepResult {
        Box box;
        double x;
        double y;
        double z;
    };

    SweepResult Sweep(const World& world, Box body, double x, double y, double z);

    BlockShape Collision(uint16_t state, int x, int z);
    std::vector<Box> Selection(uint16_t state, int x, int z);

    bool OverlapsBlock(const State& player, uint16_t wireState, int x, int y, int z, bool descending,
                       bool leatherBoots);

    bool Underwater(const State& state, const World& world);

    struct Passenger {
        double offset = 0;
        bool animal = false;
        bool shulker = false;
    };

    Passenger PassengerFor(std::string_view type, bool baby, bool marker);
    std::array<double, 3> BoatSeat(float yaw, bool chest, bool bamboo, bool multiple, bool driver,
                                   Passenger rider = {-0.35, false, false});
    std::array<float, 2> PaddleAngles(float phase, float partialTick, bool right);

    float BoatRiderYaw(float riderYaw, float boatYaw);

    enum class BoatMedium { Unknown, Air, Land, Water, Submerged, Flowing };

    struct BoatMotion {
        BoatMedium medium = BoatMedium::Unknown;
        double previousVerticalSpeed = 0;
        float turn = 0;
    };

    struct BoatControls {
        bool left = false;
        bool right = false;
        bool forward = false;
        bool back = false;
        bool noGravity = false;

        std::array<bool, 2> Paddles() const;
    };

    void TickBoat(State& boat, BoatMotion& motion, const World& world, const BoatControls& input);

    struct AttackInput {
        bool charged = false;
        bool sprinting = false;
        bool blind = false;
        bool riding = false;
        bool sword = false;
        float speed = 0;
        int knockback = 0;
        // The distance of the last tick.
        float walked = 0;
    };

    struct AttackResult {
        bool accepted = false;
        bool critical = false;
        bool sweep = false;
        int knockback = 0;
    };

    AttackResult PredictAttack(const State& state, const AttackInput& input, std::string_view target);

    using Velocity = std::array<double, 3>;
    Velocity LivingKnockback(Velocity motion, bool onGround, double resistance, double strength, double x,
                             double z);
    Velocity ObjectKnockback(Velocity motion, int level, float yaw);
    bool WithinSweep(const State& player, const Box& primary, const Box& candidate);

    float AttackStrength(uint64_t ticks, double speed, float partial = 0.5f);
}
