#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

namespace perlin::test {
    class TempDirectory {
    public:
        TempDirectory() {
            const auto parent = std::filesystem::absolute(std::filesystem::temp_directory_path());
            const auto prefix = "perlin-test-" + std::to_string(std::random_device{}()) + "-";
            unsigned attempt = 0;
            // Another test process can be using the same temporary root.
            do {
                path = parent / (prefix + std::to_string(attempt++));
            } while (!std::filesystem::create_directory(path));
        }

        TempDirectory(const TempDirectory&) = delete;
        TempDirectory& operator=(const TempDirectory&) = delete;

        ~TempDirectory() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        const std::filesystem::path& Path() const {
            return path;
        }

    private:
        std::filesystem::path path;
    };
}
