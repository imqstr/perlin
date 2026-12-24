#include "client/systems/i18n/Lang.hpp"

#include "client/systems/resources/ServerPacks.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"
#include "util/Log.hpp"
#include "util/Resources.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace perlin::i18n {
    namespace fs = std::filesystem;

    namespace detail {
        bool IsLocale(std::string_view code) {
            return !code.empty() && std::ranges::all_of(code, [](unsigned char c) {
                return std::isalnum(c) || c == '_' || c == '-';
            });
        }

        size_t LoadLayers(const std::string& code, const std::string& root, const std::string& data,
                          std::unordered_map<std::string, std::string>& out) {
            size_t files = 0;
            std::string text;

            const auto overlay = [&] {
                if (Lang::ParseJson(text, out))
                    ++files;
                else
                    Log("lang", "Ignoring invalid translation catalog for {}", code);
            };
            if (resources::Read("localization/" + code + ".json", text))
                overlay();
            // A downloaded draft can contain English placeholders. Prefer native pack translations.
            if (!data.empty() && file::Read(fs::path(data) / "lang" / (code + ".json"), text))
                overlay();
            const auto loadFile = [&](const std::string& directory, const char* folder) {
                if (file::Read(fs::path(directory) / folder / (code + ".lang"), text)) {
                    Lang::Parse(text, out);
                    ++files;
                }
            };
            if (!root.empty())
                loadFile(root, "texts");
            for (const std::string& dir : ServerPacks::Instance().Directories())
                loadFile(dir, "texts");
            if (!data.empty())
                loadFile(data, "lang");
            return files;
        }

        void ParseLanguageNames(const std::string& text, std::vector<LanguageInfo>& languages) {
            json::Value doc;
            std::string error;
            if (!json::Value::Parse(text, doc, error) || !doc.IsArray())
                return;
            for (const json::Value& entry : doc.ArrayOrEmpty()) {
                const auto& fields = entry.ArrayOrEmpty();
                if (fields.size() >= 2 && fields[0].IsString() && fields[1].IsString())
                    languages.push_back({fields[0].StringOrEmpty(), fields[1].StringOrEmpty()});
            }
        }
    }

    Lang& Lang::Get() {
        static Lang instance;
        return instance;
    }

    bool Lang::ParseJson(const std::string& text, std::unordered_map<std::string, std::string>& out) {
        json::Value doc;
        std::string error;
        if (!json::Value::Parse(text, doc, error) || !doc.IsObject())
            return false;
        const auto& entries = doc.ObjectOrEmpty();
        // Reject the entire layer before modifying any previously loaded language.
        if (entries.empty() || std::ranges::any_of(entries, [](const auto& item) {
                return item.first.empty() || !item.second.IsString();
            }))
            return false;
        for (const auto& [key, value] : entries)
            out.insert_or_assign(key, value.StringOrEmpty());
        return true;
    }

    void Lang::Parse(const std::string& text, std::unordered_map<std::string, std::string>& out) {
        constexpr std::string_view utf8Bom = "\xEF\xBB\xBF";
        size_t pos = text.starts_with(utf8Bom) ? utf8Bom.size() : 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line.starts_with("##"))
                continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos)
                continue;
            std::string value = line.substr(eq + 1);
            if (const size_t tab = value.find("\t#"); tab != std::string::npos)
                value.resize(tab);
            for (const std::string_view token : {std::string_view("~LINEBREAK~"), std::string_view("\\n")})
                for (size_t at = value.find(token); at != std::string::npos; at = value.find(token, at + 1))
                    value.replace(at, token.size(), "\n");
            out[line.substr(0, eq)] = std::move(value);
        }
    }

    void Lang::Configure(const std::string& resourceRoot, const std::string& dataDir,
                         const std::string& language) {
        std::lock_guard lock(mutex);
        const uint32_t mounted = ServerPacks::Instance().Generation();
        if (configured && root == resourceRoot && data == dataDir && configuredCode == language &&
            packs == mounted)
            return;
        configured = true;
        packs = mounted;
        root = resourceRoot;
        data = dataDir;
        configuredCode = language;
        code = detail::IsLocale(language) ? language : "en_US";
        Load();
    }

    void Lang::Load() {
        strings.clear();
        size_t files = detail::LoadLayers("en_US", root, data, strings);
        if (code != "en_US") {
            const size_t localized = detail::LoadLayers(code, root, data, strings);
            files += localized;
            if (!localized && !root.empty()) {
                Log("lang", "No strings for {}, using en_US", code);
                code = "en_US";
            }
        }
        languages.clear();
        std::string text;
        if (!root.empty() && file::Read(fs::path(root) / "texts" / "language_names.json", text))
            detail::ParseLanguageNames(text, languages);
        if (languages.empty())
            languages.push_back({"en_US", "English (United States)"});
        if (!data.empty()) {
            std::error_code ec;
            const size_t installed = languages.size();
            for (fs::directory_iterator it(fs::path(data) / "lang", ec), end; !ec && it != end;
                 it.increment(ec)) {
                const auto& path = it->path();
                if (path.extension() != ".json" || !it->is_regular_file(ec))
                    continue;
                const auto id = path.stem().string();
                if (detail::IsLocale(id) &&
                    std::ranges::find(languages, id, &LanguageInfo::code) == languages.end())
                    languages.push_back({id, id});
            }
            std::ranges::sort(languages.begin() + installed, languages.end(), {}, &LanguageInfo::code);
        }
        version++;
        Log("lang", "language {}: {} strings ({} file(s)), {} languages available", code, strings.size(),
            files, languages.size());
    }

    void Lang::LoadFromText(const std::string& primaryText, const std::string& fallbackText) {
        std::lock_guard lock(mutex);
        configured = false;
        strings.clear();
        Parse(fallbackText, strings);
        Parse(primaryText, strings);
        version++;
    }

    bool Lang::Find(const std::string& key, std::string& out) const {
        std::shared_lock lock(mutex);
        const auto it = strings.find(key);
        if (it == strings.end())
            return false;
        out = it->second;
        return true;
    }

    bool Lang::Has(const std::string& key) const {
        std::shared_lock lock(mutex);
        return strings.contains(key);
    }

    std::string Lang::Tr(const std::string& key) const {
        std::string out;
        return Find(key, out) ? out : key;
    }

    std::string Lang::Tr(const std::string& key, const std::vector<std::string>& args) const {
        std::string pattern;
        if (!Find(key, pattern))
            return key;
        return Format(pattern, args);
    }

    std::string Lang::Format(const std::string& pattern, const std::vector<std::string>& args) {
        std::string out;
        out.reserve(pattern.size());
        size_t next = 0;
        for (size_t i = 0; i < pattern.size(); i++) {
            const char c = pattern[i];
            if (c != '%' || i + 1 >= pattern.size()) {
                out.push_back(c);
                continue;
            }
            const char n = pattern[i + 1];
            if (n == '%') {
                out.push_back('%');
                i++;
            } else if (n == 's' || n == 'd') {
                if (next < args.size())
                    out += args[next];
                next++;
                i++;
            } else if (std::isdigit(static_cast<unsigned char>(n))) {
                size_t j = i + 1;
                size_t index = 0;
                while (j < pattern.size() && std::isdigit(static_cast<unsigned char>(pattern[j])))
                    index = index * 10 + static_cast<size_t>(pattern[j++] - '0');
                if (j + 1 < pattern.size() && pattern[j] == '$' &&
                    (pattern[j + 1] == 's' || pattern[j + 1] == 'd')) {
                    if (index >= 1 && index <= args.size())
                        out += args[index - 1];
                    i = j + 1;
                } else if (index >= 1 && index <= args.size()) {
                    out += args[index - 1];
                    i = j - 1;
                } else {
                    out.push_back(c);
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    std::vector<LanguageInfo> Lang::Languages() const {
        std::shared_lock lock(mutex);
        return languages;
    }
}
