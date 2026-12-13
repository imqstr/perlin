#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine {
    namespace detail {
        inline constexpr std::size_t MaxSplashListBytes{ 1U << 20 };
    }
    inline constexpr std::size_t MaxMenuSplashes{ 4096 };
    inline constexpr std::size_t MaxSplashTextBytes{ 8192 };
    inline constexpr std::size_t MaxSplashRequirements{ 64 };
    inline constexpr std::size_t MaxSplashRequirementBytes{ 128 };
    struct MenuSplashEntry {
        std::string mText{};
        std::vector<std::string> mRequirements{};
    };
    [[nodiscard]] std::optional<std::vector<MenuSplashEntry>> readMenuSplashList(std::string_view json);
    struct MenuSplashState {
        std::vector<MenuSplashEntry> mRegular{};
        std::vector<MenuSplashEntry> mTrialEntries{};
        std::vector<std::string> mSatisfiedRequirements{};
        std::string mFont{ "default" };
        std::uint64_t mSelectionSeed{};
        float mFontScale{ 1 };
        bool mTrial{};
        bool mScreenAnimations{ true };
    };
} // namespace perlin::ui::engine
