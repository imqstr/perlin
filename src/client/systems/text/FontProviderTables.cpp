#include "client/systems/text/FontProviderTables.hpp"

#include "util/JsonValue.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"

#include <utility>

namespace perlin::ui {
    namespace {
        bool ReadTable(const json::Value& root, const char* key, size_t expected, std::vector<uint32_t>& out,
                       std::string& error) {
            const json::Value* list = root.Find(key);
            if (!list || !list->IsArray()) {
                error = std::string("glyph table '") + key + "' is missing";
                return false;
            }
            const auto& cells = list->ArrayOrEmpty();
            if (cells.size() != expected) {
                error = std::string("glyph table '") + key + "' has " + std::to_string(cells.size()) +
                        " entries, expected " + std::to_string(expected);
                return false;
            }
            out.clear();
            out.reserve(expected);
            constexpr uint32_t maxCodePoint = 0x10FFFF;
            for (const json::Value& cell : cells) {
                // Integral real numbers are valid too. Use an out-of-range fallback for non-numbers.
                const double codePoint = cell.NumberOr(-1.0);
                if (codePoint < 0 || codePoint > maxCodePoint ||
                    codePoint != static_cast<double>(static_cast<uint32_t>(codePoint))) {
                    error = std::string("glyph table '") + key + "' holds a value that is not a code point";
                    return false;
                }
                out.push_back(static_cast<uint32_t>(codePoint));
            }
            return true;
        }
    }

    bool ParseFontProviderTables(std::string_view text, FontProviderTables& out, std::string& error) {
        json::Value root;
        std::string parseError;
        if (!json::Value::Parse(text, root, parseError)) {
            error = "glyph tables are not valid JSON: " + parseError;
            return false;
        }
        FontProviderTables parsed;
        if (!ReadTable(root, "nonlatin", FontProviderTables::kNonlatinCells, parsed.nonlatin, error) ||
            !ReadTable(root, "accented", FontProviderTables::kAccentedCells, parsed.accented, error))
            return false;
        out = std::move(parsed);
        return true;
    }

    bool LoadFontProviderTables(FontProviderTables& out, std::string& error) {
        const std::string text = resources::ReadText(resources::path::kFontGlyphTables);
        if (text.empty()) {
            error = "resource missing: " + std::string(resources::path::kFontGlyphTables);
            return false;
        }
        return ParseFontProviderTables(text, out, error);
    }
}
