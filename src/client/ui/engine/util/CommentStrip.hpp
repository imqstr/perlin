#pragma once
#include "client/ui/engine/pch.hpp"

#include <algorithm>
#include <string>
#include <string_view>

namespace perlin::ui::engine {
    inline constexpr std::string_view LineCommentOpen{ "//" };
    inline constexpr std::string_view BlockCommentOpen{ "/*" };
    inline constexpr std::string_view BlockCommentClose{ "*/" };

    [[nodiscard]] inline std::string stripCComments(const std::string_view text) {
        std::string out{};
        out.reserve(text.size());
        for (std::size_t index{}; index < text.size(); ++index) {
            if (text.compare(index, LineCommentOpen.size(), LineCommentOpen) == 0) {
                index = std::min(text.find('\n', index), text.size()) - 1;
            } else if (text.compare(index, BlockCommentOpen.size(), BlockCommentOpen) == 0) {
                const auto end = text.find(BlockCommentClose, index + BlockCommentOpen.size());
                index = end == std::string_view::npos ? text.size() : end + 1;
                out += ' ';
            } else {
                out += text[index];
            }
        }
        return out;
    }

    [[nodiscard]] inline std::string stripCommentsFromLine(const std::string_view text) {
        std::string out{};
        for (std::size_t index{}; index < text.size(); ++index) {
            if (text.compare(index, LineCommentOpen.size(), LineCommentOpen) == 0) {
                break;
            }
            if (text.compare(index, BlockCommentOpen.size(), BlockCommentOpen) == 0) {
                const auto end = text.find(BlockCommentClose, index + BlockCommentOpen.size());
                if (end == std::string_view::npos) {
                    break;
                }
                index = end + 1;
                out += ' ';
                continue;
            }
            out += text[index];
        }
        return out;
    }
} // namespace perlin::ui::engine
