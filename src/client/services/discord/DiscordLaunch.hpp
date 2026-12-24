#pragma once

#include <string_view>

namespace perlin::discord {
    // Registration and rich presence must refer to the same Discord application.
    inline constexpr char kApplicationId[] = "1568359857915039784";
    inline constexpr char kJoinPrefix[] = "perlin1:";
    inline constexpr std::string_view kLaunchUrlPrefix = "perlin://";
}
