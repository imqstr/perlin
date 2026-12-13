#pragma once
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/util/ByteText.hpp"
#include "client/ui/engine/util/LenientJson.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>
#include <utility>

namespace perlin::ui::engine::content::detail {
    inline constexpr std::size_t MaxPackLayers{ 256 };
    inline constexpr std::size_t MaxPackFiles{ 65536 };
    inline constexpr std::size_t MaxStackText{ 64U << 20 };
    inline constexpr std::size_t MaxDomTokens{ 1U << 20 };
    inline constexpr std::size_t MaxFileTokens{ 1U << 18 };

    struct DomBudget {
        std::size_t mBytes{};
        std::size_t mTokens{};

        [[nodiscard]] std::expected<LenientJson, ContentError> parse(const UiPackFile& file, std::uint32_t pack) {
            const auto text = byteText(file.mBytes);
            const auto limit = [&]() { return std::unexpected(ContentError{ ContentIssue::Limit, pack, file.mPath, {} }); };
            if (text.size() > MaxLenientJsonBytes || text.size() > MaxStackText - this->mBytes) return limit();
            this->mBytes += text.size();
            std::size_t tokens{ 1 };
            bool quoted{};
            for (std::size_t i{}; i < text.size(); ++i) {
                const char c = text[i];
                if (quoted && c == '\\') {
                    ++i;
                    continue;
                }
                if (c == '"') {
                    quoted = !quoted;
                    continue;
                }
                if (quoted) continue;
                if (c == '/' && i + 1 < text.size()) {
                    if (text[i + 1] == '/') {
                        i = text.find('\n', i + 2);
                        if (i == text.npos) break;
                        continue;
                    }
                    if (text[i + 1] == '*') {
                        i = text.find("*/", i + 2);
                        if (i == text.npos) break;
                        ++i;
                        continue;
                    }
                }
                if (c == '[' || c == '{' || c == ',' || c == ':') {
                    if (++tokens > MaxFileTokens) return limit();
                }
            }
            if (tokens > MaxDomTokens - this->mTokens) return limit();
            this->mTokens += tokens;
            auto doc = LenientJson::parse(text);
            if (!doc) return std::unexpected(ContentError{ ContentIssue::InvalidJson, pack, file.mPath, doc.error() });
            return std::move(*doc);
        }
    };

} // namespace perlin::ui::engine::content::detail
