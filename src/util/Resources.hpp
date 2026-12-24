#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace perlin::resources {
    using Provider = bool (*)(const char* name, const uint8_t** data, size_t* size);
    void SetProvider(Provider provider);

    bool Read(const std::string& name, std::string& out);
    // Without a copy of a file that is part of the program.
    bool Use(const std::string& name, const std::function<void(std::string_view)>& use);
    std::string ReadText(const std::string& name);
    std::string ReadRequiredText(const std::string& name);
}
