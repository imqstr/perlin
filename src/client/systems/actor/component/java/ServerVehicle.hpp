#pragma once
#include <glm/glm.hpp>
#include <string_view>

namespace perlin::entity {
    // A boat or minecart of 1.8.9. The client takes longer to follow the server than with a mob.
    struct ServerVehicle {
        int steps;
        bool drifts;            // An empty boat keeps its motion once it has arrived.
        bool steered = false;   // The local player has moved it.
        glm::dvec3 motion{0.0}; // The last one that the server sent.
    };

    struct ServerVehicleType {
        std::string_view type;
        ServerVehicle vehicle;
    };
    inline constexpr ServerVehicleType serverVehicles[] = {
        {"minecraft:boat", {.steps = 8, .drifts = true}},
        {"minecraft:minecart", {.steps = 5, .drifts = false}},
    };
}
