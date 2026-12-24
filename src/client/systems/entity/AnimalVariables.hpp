#pragma once
#include "client/systems/entity/EntityQuery.hpp"

#include <array>
#include <optional>
#include <string_view>

namespace perlin::entity {
    // The variables that the game sets for one kind of animal, vehicle or stand.
    void SetAnimalVariables(const QueryContext& c, molang::VariableTable& vars);
    // Queries about the poses that the game moves itself. They are 0 in the Java look.
    std::optional<double> AnimalQuery(const QueryContext& c, std::string_view name);
    // Pitch and yaw in radians of the left (0) or right (1) paddle.
    std::array<float, 2> BoatPaddleAngles(const Entity& boat, int side, float partial);
}
