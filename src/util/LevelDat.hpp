#pragma once
#include "util/Nbt.hpp"

#include <cstdint>
#include <filesystem>

namespace perlin {
    // A Bedrock world's level.dat: the storage version, the length, then the root compound.
    bool ReadLevelDat(const std::filesystem::path& path, nbt::Value& root, uint32_t& storageVersion);
    bool WriteLevelDat(const std::filesystem::path& path, const nbt::Value& root, uint32_t storageVersion);
}
