#pragma once

#if !defined(PERLIN_VERSION) && __has_include("PerlinReleaseVersion.hpp")
#include "PerlinReleaseVersion.hpp"
#endif
#ifndef PERLIN_VERSION
#define PERLIN_VERSION "dev"
#endif

namespace perlin {
    inline constexpr const char* kVersion = PERLIN_VERSION;
}
