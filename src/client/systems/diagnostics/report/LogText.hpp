#pragma once

#include <cstddef>
#include <filesystem>
#include <istream>
#include <string>
#include <string_view>

namespace perlin::report {
    inline constexpr size_t kLogLimit = 1024 * 1024;
    inline constexpr size_t kLogHead = 64 * 1024;

    // The whole log, or its start and its end when it is longer. Sign-in tokens are masked.
    std::string ReadLog(std::istream& in);
    std::string ReadLog(const std::filesystem::path& path);

    std::string MaskTokens(std::string_view text);
}
