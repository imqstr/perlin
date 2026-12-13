#pragma once

// Shared include surface for the JSON UI engine. The engine is compiled as
// part of the Perlin client, so this header deliberately stays small: only
// the standard library facilities and GLM types the engine expects.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
