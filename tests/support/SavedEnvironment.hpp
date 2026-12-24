#pragma once
#include "util/EnvVar.hpp"

#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace perlin::test {
    // Puts back the environment variables that a test changes.
    class SavedEnvironment {
    public:
        SavedEnvironment(std::initializer_list<const char*> names) {
            for (const char* name : names) {
                const char* value = std::getenv(name);
                values.emplace_back(name, value ? std::optional<std::string>(value) : std::nullopt);
            }
        }
        SavedEnvironment(const SavedEnvironment&) = delete;
        SavedEnvironment& operator=(const SavedEnvironment&) = delete;
        ~SavedEnvironment() {
            for (const auto& [name, value] : values) {
                value ? env::Set(name, *value) : env::Unset(name);
            }
        }

    private:
        std::vector<std::pair<std::string, std::optional<std::string>>> values;
    };
}
