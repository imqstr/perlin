#pragma once

namespace perlin::server {
    // What a starting world is doing, in this order.
    enum class StartStep { OpenWorld, LoadData, PrepareTerrain, LoadMods, Ready };
}
