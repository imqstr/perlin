#pragma once

namespace perlin::server::player {
    struct Permissions {
        bool isOperator = false;
        bool isVisitor = false; // looks, but touches nothing
    };
}
