#include "client/ui/engine/json/layout/LayoutAxis.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
namespace perlin::ui::engine::json {
    std::optional<LayoutAxis> parseLayoutAxis(std::string_view input) {
        if (input.empty() || input.size() > 512) return {};
        if (input == "fill") return LayoutAxis{ .mFill = 1. };
        if (input == "default") return LayoutAxis{ .mNatural = 1. };
        std::string folded(input);
        for (auto& ch : folded)
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        input = folded;
        const auto spaces = [&] {
            while (!input.empty() && input.find_first_of(" \t\r\n") == 0)
                input.remove_prefix(1);
        };
        LayoutAxis out;
        double sign = 1.;
        std::size_t terms{};
        bool parsed{};
        while (!input.empty()) {
            spaces();
            if (input.empty()) break;
            if (input.front() == '-' || input.front() == '+') {
                sign = input.front() == '-' ? -1. : 1.;
                input.remove_prefix(1);
                spaces();
            }
            if (input.empty() || input.front() == '-' || input.front() == '+') return {};
            double value{};
            const auto [end, error] = std::from_chars(input.data(), input.data() + input.size(), value);
            if (error != std::errc{} || !std::isfinite(value)) return {};
            input.remove_prefix(static_cast<std::size_t>(end - input.data()));
            spaces();
            parsed = true;
            double* coefficient{};
            if (input.starts_with("px")) {
                coefficient = &out.mUnits;
                input.remove_prefix(2);
            } else if (input.starts_with('%')) {
                input.remove_prefix(1);
                coefficient = &out.mParent;
                value /= 100.;
                if (input.starts_with("cm") || input.starts_with("sm")) {
                    const bool sibling = input.front() == 's';
                    coefficient = sibling ? &out.mRemaining : &out.mChildMax;
                    if (sibling && !terms) out.mStartsSibling = true;
                    value = 1.;
                    input.remove_prefix(2);
                } else if (!input.empty() && std::string_view("cxy").find(input.front()) != std::string_view::npos) {
                    coefficient = input.front() == 'c' ? &out.mChildSum : input.front() == 'x' ? &out.mSelfX : &out.mSelfY;
                    input.remove_prefix(1);
                } else {
                    spaces();
                    while (!input.empty() && input.front() >= 'a' && input.front() <= 'z')
                        input.remove_prefix(1);
                }
            } else {
                out.mDangling = true;
                continue;
            }
            if (++terms > 32) return {};
            *coefficient += sign * value;
            if (!std::isfinite(*coefficient)) return {};
        }
        if (!parsed) out.mDangling = true;
        return out;
    }
} // namespace perlin::ui::engine::json
