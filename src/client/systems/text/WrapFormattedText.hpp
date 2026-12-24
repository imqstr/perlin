#pragma once
#include "client/systems/text/FormatCodes.hpp"
#include "client/systems/text/McFont.hpp"
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui {
    inline size_t NextWrapChar(std::string_view text, size_t pos) {
        if (pos >= text.size())
            return text.size();
        do {
            ++pos;
        } while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80);
        return pos;
    }
    struct WrappedSourceRange {
        size_t begin, end, carry;
    };
    inline std::vector<std::string> WrapFormattedText(const McFont& font, const std::string& text, int width,
                                                      std::vector<WrappedSourceRange>* ranges = nullptr) {
        constexpr uint32_t sectionSign = 0xA7;
        std::vector<std::string> out;
        std::string_view rest = text;
        std::string carry;
        size_t offset = 0;
        const bool java = McFont::JavaMetrics();
        while (true) {
            const size_t lineEnd = std::min(rest.find('\n'), rest.size());
            const std::string_view paragraph = rest.substr(0, lineEnd);
            const float fullWidth =
                carry.empty() ? font.Width(paragraph) : font.Width(carry + std::string(paragraph));
            const bool fits = fullWidth <= static_cast<float>(width);
            size_t fit = 0, lastSpace = std::string::npos;
            int bracketDepth = 0;
            // Keep the prefix width incremental. A format code changes the width of later glyphs.
            bool bold = false;
            float prefixWidth = 0.0f;
            const auto applyStyle = [&](uint32_t code) {
                if (code == 'l' || code == 'L')
                    bold = true;
                else if (code == 'r' || code == 'R')
                    bold = false;
            };
            const auto addGlyph = [&](uint32_t codepoint) {
                const float advance = font.Advance(codepoint);
                prefixWidth += advance + (bold && advance > 0 ? 1.0f : 0.0f);
            };
            size_t carryOffset = 0;
            uint32_t carried;
            while (McFont::Next(carry, carryOffset, carried)) {
                if (carried == sectionSign) {
                    uint32_t code;
                    if (McFont::Next(carry, carryOffset, code))
                        applyStyle(code);
                } else {
                    addGlyph(carried);
                }
            }
            for (size_t i = 0; !fits && i < lineEnd;) {
                size_t next;
                if (rest.compare(i, 2, "\xC2\xA7") == 0 && i + 2 < rest.size()) {
                    next = NextWrapChar(rest, i + 2);
                    size_t codeOffset = i + 2;
                    uint32_t code = 0;
                    if (McFont::Next(rest, codeOffset, code))
                        applyStyle(code);
                } else {
                    next = NextWrapChar(rest, i);
                    size_t glyphOffset = i;
                    uint32_t codepoint = 0;
                    if (McFont::Next(rest, glyphOffset, codepoint) && codepoint != sectionSign)
                        addGlyph(codepoint);
                }
                if (prefixWidth > static_cast<float>(width))
                    break;
                fit = next;
                if (!java && rest[i] == '[')
                    bracketDepth++;
                else if (!java && rest[i] == ']' && bracketDepth > 0)
                    bracketDepth--;
                if (rest[i] == ' ' && bracketDepth == 0) {
                    // Java 1.8.9 keeps the separating space at the start of the next line.
                    lastSpace = java ? i : next;
                }
                i = next;
            }
            if (fits)
                fit = lineEnd;
            else if (fit == 0)
                fit = NextWrapChar(rest, 0);
            size_t cut = fit;
            if (lastSpace != std::string::npos && fit < rest.size() && (!java || lastSpace > 0))
                cut = lastSpace;
            out.push_back(carry);
            out.back() += rest.substr(0, cut);
            if (ranges)
                ranges->push_back({offset, offset + cut, carry.size()});
            if (cut < rest.size() && rest[cut] == '\n')
                ++cut;
            offset += cut;

            FormatState state;
            const std::string& line = out.back();
            for (size_t i = 0; i < line.size();) {
                uint32_t cp = 0;
                if (!McFont::Next(line, i, cp))
                    break;
                uint32_t code = 0;
                if (cp == sectionSign && McFont::Next(line, i, code))
                    state.Apply(code);
            }
            carry = state.Codes();
            rest.remove_prefix(cut);
            if (rest.empty())
                break;
        }
        return out;
    }

}
