#pragma once
#include "client/systems/entity/EntityQuery.hpp"

namespace perlin::entity {
    // The variables that the game itself gives to the scripts of a mob.
    void SetMobVariables(const QueryContext& c, molang::VariableTable& vars);
}
