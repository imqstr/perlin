#include "client/ui/engine/pch.hpp"
#include "client/ui/engine/util/FormattingCodes.hpp"

#include <algorithm>
#include <cctype>

namespace perlin::ui::engine {
    std::optional<char> firstColorCode(std::string_view text) {
        constexpr std::string_view StyleCodes{ "klor" };
        for (auto sign = text.find(SectionSign); sign != std::string_view::npos;
             sign = text.find(SectionSign, sign + SectionSign.size())) {
            const auto codeIndex = sign + SectionSign.size();
            if (codeIndex >= text.size()) break;
            const auto code = static_cast<char>(std::tolower(static_cast<unsigned char>(text[codeIndex])));
            if (StyleCodes.find(code) == std::string_view::npos) return code;
        }
        return std::nullopt;
    }

    std::string stripFormattingCodes(std::string_view text) {
        std::string plain{};
        plain.reserve(text.size());
        for (auto sign = text.find(SectionSign); sign != std::string_view::npos; sign = text.find(SectionSign)) {
            plain += text.substr(0, sign);
            text.remove_prefix(std::min(sign + SectionSign.size() + 1, text.size()));
        }
        plain += text;
        return plain;
    }
} // namespace perlin::ui::engine
