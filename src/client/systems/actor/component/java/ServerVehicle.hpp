#pragma once
#include <glm/glm.hpp>

namespace perlin::entity {
    // A boat or minecart of 1.8.9. The client takes longer to follow the server than with a mob.
    struct ServerVehicle {
        int steps;
        bool drifts;            // An empty boat keeps its motion once it has arrived.
        bool steered = false;   // The local player has moved it.
        glm::dvec3 motion{0.0}; // The last one that the server sent.
    };
}
