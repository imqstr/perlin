#pragma once
#include "network/java/JavaTextures.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include <memory>
namespace perlin::java {
    std::shared_ptr<const entity::SkinData> DownloadTextures(const Textures& textures);
}
