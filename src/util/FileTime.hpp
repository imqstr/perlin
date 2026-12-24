#pragma once
#include <chrono>
#include <filesystem>

namespace perlin {
    // Goes through the present moment: the file clock starts elsewhere on each system and not every one converts it.
    inline std::chrono::system_clock::time_point ToSystemTime(std::filesystem::file_time_type time) {
        return std::chrono::system_clock::now() +
               std::chrono::duration_cast<std::chrono::system_clock::duration>(
                   time - std::filesystem::file_time_type::clock::now());
    }
}
