#pragma once
#include <array>
#include <cstdint>
#include <glm/vec3.hpp>

namespace perlin::movement {
    struct JavaVehicle {
        enum class Kind { Other, Horse, Boat, ChestBoat };
        struct Steering {
            bool left = false, right = false, forward = false, back = false;

            std::array<bool, 2> paddles() const {
                return {forward || (right && !left), forward || (left && !right)};
            }
        };

        Kind kind = Kind::Other;
        bool driven = false;
        Steering steering;
        uint64_t runtime = 0, spawn = 0;
        uint32_t corrections = 0;
        glm::dvec3 position{0.0}, velocity{0.0};
        float yaw = 0, pitch = 0;
        bool onGround = false, weightless = false, bamboo = false;
        int passenger = 0, passengers = 0;

        bool boat() const {
            return kind == Kind::Boat || kind == Kind::ChestBoat;
        }
    };
}
