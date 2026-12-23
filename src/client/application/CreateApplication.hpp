#pragma once
#include "client/platform/Application.hpp"

namespace perlin {
    std::unique_ptr<Application> CreateApplication(const LaunchArgs& args);
}
