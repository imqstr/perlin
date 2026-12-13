#pragma once
#include <optional>
#include <string_view>
namespace perlin::ui::engine::json {
    struct LayoutAxis {
        double mUnits{};
        double mParent{};
        double mChildSum{};
        double mChildMax{};
        double mRemaining{};
        double mSelfX{};
        double mSelfY{};
        double mNatural{};
        double mFill{};
        bool mStartsSibling{};
        bool mDangling{};
    };
    std::optional<LayoutAxis> parseLayoutAxis(std::string_view input);
} // namespace perlin::ui::engine::json
