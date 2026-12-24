#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace perlin::mods {
    // Kept code is run as it is, so nothing but Perlin may write to the folder. Set once, before any mod loads.
    void SetNativeCodeFolder(std::filesystem::path folder);
    std::optional<std::vector<uint8_t>> KeptNativeCode(std::span<const uint8_t> wasm);
    void KeepNativeCode(std::span<const uint8_t> wasm, std::span<const uint8_t> code);
}
