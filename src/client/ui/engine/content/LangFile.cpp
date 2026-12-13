#include "client/ui/engine/content/UiContent.hpp"

#include "client/ui/engine/content/PackParsing.hpp"
#include "client/ui/engine/util/ByteText.hpp"
#include "client/ui/engine/util/LenientJson.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::ui::engine::content {
    namespace {
        std::string decodeLangField(std::string_view text) {
            std::string value{};
            value.reserve(text.size());
            for (std::size_t i{}; i < text.size(); ++i) {
                const char c = text[i];
                if (c != '\\' || i + 1 == text.size()) {
                    value += c;
                    continue;
                }
                switch (text[++i]) {
                case 'n':
                    value += '\n';
                    break;
                case 'r':
                    value += '\r';
                    break;
                case 't':
                    value += '\t';
                    break;
                case '#':
                case '=':
                case '\\':
                    value += text[i];
                    break;
                default:
                    value += '\\';
                    value += text[i];
                    break;
                }
            }
            return value;
        }
        void parseLangLine(std::string_view line, std::uint32_t pack, StringTable& table) {
            if (line.ends_with('\r')) line.remove_suffix(1);
            if (line.empty() || line.starts_with('#')) return;
            std::size_t equal = line.npos;
            for (std::size_t i{}; i < line.size(); ++i) {
                if (line[i] == '\\') {
                    ++i;
                    continue;
                }
                if (line[i] == '=' && equal == line.npos) {
                    equal = i;
                    continue;
                }
                if (line.substr(i).starts_with("##") || line.substr(i).starts_with("\t#")) {
                    line = line.substr(0, i);
                    break;
                }
            }
            if (equal == line.npos || equal == 0) return;
            auto key = decodeLangField(line.substr(0, equal));
            constexpr std::size_t MaxKeys{ 262144 };
            if (table.mEntries.size() >= MaxKeys && !table.mEntries.contains(key)) {
                table.mLimitExceeded = true;
                return;
            }
            table.mEntries.insert_or_assign(std::move(key), LangEntry{ decodeLangField(line.substr(equal + 1)), pack });
        }
    } // namespace

    StringTable mergeLang(std::span<const LangInput> filesLowestFirst) {
        StringTable table{};
        std::size_t bytes{};
        if (filesLowestFirst.size() > detail::MaxPackFiles) {
            table.mLimitExceeded = true;
            return table;
        }
        for (const auto& file : filesLowestFirst) {
            if (file.mBytes.size() > MaxLenientJsonBytes || file.mBytes.size() > detail::MaxStackText - bytes) {
                table.mLimitExceeded = true;
                break;
            }
            bytes += file.mBytes.size();
            auto text = byteText(file.mBytes);
            constexpr std::string_view Bom{ "\xEF\xBB\xBF" };
            if (text.starts_with(Bom)) text.remove_prefix(Bom.size());
            while (!text.empty()) {
                auto end = text.find('\n');
                parseLangLine(text.substr(0, end), file.mPackIndex, table);
                if (table.mLimitExceeded || end == text.npos) break;
                text.remove_prefix(end + 1);
            }
            if (table.mLimitExceeded) break;
            ++table.mFilesRead;
        }
        return table;
    }
} // namespace perlin::ui::engine::content
