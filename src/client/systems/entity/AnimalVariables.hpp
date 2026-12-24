#pragma once
#include "client/systems/entity/EntityQuery.hpp"

#include <array>
#include <string_view>
#include <unordered_map>

namespace perlin::entity {
    // The variables that the game sets for one kind of animal, vehicle or stand.
    void SetAnimalVariables(const QueryContext& c, molang::VariableTable& vars);
    // Queries about the poses that the game moves itself. They are 0 in the Java look.
    using AnimalQuery = double (*)(const QueryContext&);
    const std::unordered_map<std::string_view, AnimalQuery>& AnimalQueries();
    // Pitch and yaw in radians of the left (0) or right (1) paddle.
    std::array<float, 2> BoatPaddleAngles(const Entity& boat, int side, float partial);
}
