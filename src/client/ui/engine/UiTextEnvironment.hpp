#pragma once
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include "client/ui/engine/util/UniqueFunction.hpp"
namespace perlin::ui::engine {
    struct UiTextEnvironment {
        std::string mLocale{};
        bool mPlayerFiltering{};
        bool mLocalFiltering{};
        bool mTextContext{};
        UniqueFunction<void(std::string_view, std::span<std::uint8_t>)> mMarkProfanity{};
    };
} // namespace perlin::ui::engine
