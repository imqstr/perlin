#pragma once
#include <string_view>

namespace perlin::server::actor {
    struct TemptedBy {
        std::string_view items;
    };
}
