#include "client/systems/text/FormatCodes.hpp"
#include "client/systems/text/JavaFont189.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::ui {
    static bool BuiltinFormatCodeColor(char code, uint32_t& rgb);

    bool FormatCodeColor(char code, uint32_t& rgb) {
        if (code == '~') {
            rgb = 0x5555FF;
            return true;
        }
        if (!BuiltinFormatCodeColor(code, rgb))
            return false;
        FormatColorOverride(code, rgb);
        return true;
    }

    // The palette of the Bedrock client (Minecraft.Windows.exe), including the material colours g-v.
    static bool BuiltinFormatCodeColor(char code, uint32_t& rgb) {
        switch (std::tolower(static_cast<unsigned char>(code))) {
        case '0':
            rgb = 0x000000;
            return true;
        case '1':
            rgb = 0x0000AA;
            return true;
        case '2':
            rgb = 0x00AA00;
            return true;
        case '3':
            rgb = 0x00AAAA;
            return true;
        case '4':
            rgb = 0xAA0000;
            return true;
        case '5':
            rgb = 0xAA00AA;
            return true;
        case '6':
            rgb = 0xFFAA00;
            return true;
        case '7':
            rgb = 0xAAAAAA;
            return true;
        case '8':
            rgb = 0x555555;
            return true;
        case '9':
            rgb = 0x5555FF;
            return true;
        case 'a':
            rgb = 0x55FF55;
            return true;
        case 'b':
            rgb = 0x55FFFF;
            return true;
        case 'c':
            rgb = 0xFF5555;
            return true;
        case 'd':
            rgb = 0xFF55FF;
            return true;
        case 'e':
            rgb = 0xFFFF55;
            return true;
        case 'f':
            rgb = 0xFFFFFF;
            return true;
        case 'g':
            rgb = 0xDED605;
            return true;
        case 'h':
            rgb = 0xE3D4D1;
            return true;
        case 'i':
            rgb = 0xCECACA;
            return true;
        case 'j':
            rgb = 0x443A3B;
            return true;
        case 'm':
            rgb = 0x971607;
            return true;
        case 'n':
            rgb = 0xB4684D;
            return true;
        case 'p':
            rgb = 0xDEB12D;
            return true;
        case 'q':
            rgb = 0x11A036;
            return true;
        case 's':
            rgb = 0x2CBAA8;
            return true;
        case 't':
            rgb = 0x21497B;
            return true;
        case 'u':
            rgb = 0x9A5CC6;
            return true;
        case 'v':
            rgb = 0xEC7214;
            return true;
        default:
            return false;
        }
    }

    bool FormatState::Apply(uint32_t code) {
        if (code >= 0x80)
            return false;
        const char c = static_cast<char>(std::tolower(static_cast<int>(code)));
        uint32_t color = 0;
        if (FormatCodeColor(c, color)) {
            hasColor = true;
            rgb = color;
            colorCode = c;
            return true;
        }
        switch (c) {
        case 'l':
            bold = true;
            return true;
        case 'o':
            italic = true;
            return true;
        case 'k':
            obfuscated = true;
            return true;
        case '{':
            strike = true;
            return true;
        case '}':
            underline = true;
            return true;
        case 'r':
            *this = FormatState{};
            return true;
        default:
            return false;
        }
    }

    std::string FormatState::Codes() const {
        std::string out;
        const auto add = [&](char c) {
            out += "\xC2\xA7";
            out += c;
        };
        if (hasColor)
            add(colorCode);
        if (bold)
            add('l');
        if (italic)
            add('o');
        if (obfuscated)
            add('k');
        if (strike)
            add('{');
        if (underline)
            add('}');
        return out;
    }

    namespace {

        size_t CodepointBytes(const std::string& text, size_t offset) {
            // Unknown codes still consume a complete character, or the remaining truncated bytes.
            const auto lead = static_cast<unsigned char>(text[offset]);
            size_t length = 1;
            if ((lead & 0xe0) == 0xc0)
                length = 2;
            else if ((lead & 0xf0) == 0xe0)
                length = 3;
            else if ((lead & 0xf8) == 0xf0)
                length = 4;
            return std::min(length, text.size() - offset);
        }

        bool HasSectionSign(const std::string& text, size_t offset) {
            return static_cast<unsigned char>(text[offset]) == 0xC2 &&
                   static_cast<unsigned char>(text[offset + 1]) == 0xA7;
        }

        size_t PlainEnd(const std::string& text, size_t offset) {
            while (offset < text.size() && text[offset] != '\xC2' && text[offset] != '\n' &&
                   text[offset] != '\r')
                ++offset;
            return offset;
        }
    }

    bool IsFormatCode(const std::string& text, size_t offset) {
        return offset + 2 < text.size() && HasSectionSign(text, offset);
    }

    std::string StripFormatCodes(const std::string& text) {
        std::string out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size();) {
            if (IsFormatCode(text, i)) {
                i += 2 + CodepointBytes(text, i + 2);
                continue;
            }
            const size_t end = std::min(text.find('\xC2', i + 1), text.size());
            out.append(text, i, end - i);
            i = end;
        }
        return out;
    }

    namespace {
        std::string Scramble(const std::string& in) {
            // Java swaps every glyph but the space for a random one of the same width.
            constexpr char firstGlyph = '!', lastGlyph = '~';
            static const auto kClasses = [] {
                std::array<std::string, 16> classes;
                for (char c = firstGlyph; c <= lastGlyph; ++c)
                    classes[static_cast<size_t>(font189::CharWidth(static_cast<uint8_t>(c)))] += c;
                return classes;
            }();
            // Preserve the process-wide xorshift32 sequence. Only replaceable glyphs advance it.
            static uint32_t state = 0x9E3779B9u;
            std::string out = in;
            for (char& c : out) {
                if (c < firstGlyph || c > lastGlyph)
                    continue;
                const std::string& set =
                    kClasses[static_cast<size_t>(font189::CharWidth(static_cast<uint8_t>(c)))];
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                c = set[state % set.size()];
            }
            return out;
        }
    }

    std::vector<FormatRun> ParseFormatCodes(const std::string& text, bool breaks) {
        std::vector<FormatRun> runs;
        std::string chunk;
        FormatState style;
        std::string carry;
        const auto flush = [&](bool last = false) {
            if (chunk.empty())
                return;
            if (!last && chunk.find_first_not_of(" \t") == std::string::npos) {
                carry += chunk;
                chunk.clear();
                return;
            }
            if (!carry.empty()) {
                chunk.insert(0, carry);
                carry.clear();
            }
            FormatRun run;
            run.text = style.obfuscated ? Scramble(chunk) : chunk;
            run.hasColor = style.hasColor;
            run.rgb = style.rgb;
            run.bold = style.bold;
            run.italic = style.italic;
            run.strike = style.strike;
            run.underline = style.underline;
            runs.push_back(std::move(run));
            chunk.clear();
        };
        for (size_t i = 0; i < text.size();) {
            if (const size_t end = PlainEnd(text, i); end != i) {
                chunk.append(text, i, end - i);
                i = end;
                continue;
            }
            if (IsFormatCode(text, i)) {
                flush();
                style.Apply(static_cast<unsigned char>(text[i + 2]));
                i += 2 + CodepointBytes(text, i + 2);
                continue;
            }

            if (i + 1 < text.size() && HasSectionSign(text, i)) {
                i += 2;
                continue;
            }
            const char c = text[i++];
            if (c == '\r')
                continue;
            if (c == '\n') {
                if (breaks) {
                    flush();
                    FormatRun lineBreak;
                    lineBreak.lineBreak = true;
                    runs.push_back(std::move(lineBreak));
                } else
                    chunk += ' ';
                continue;
            }
            chunk += c;
        }
        chunk.insert(0, carry);
        flush(true);
        return runs;
    }

}
