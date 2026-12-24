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

        fs::file_time_type WriteTime(const fs::path& path) {
            std::error_code ec;
            return fs::last_write_time(path, ec);
        }

        template <class Add> void ForEachText(std::string_view text, Add&& add) {
            constexpr std::string_view utf8Bom = "\xEF\xBB\xBF";
            size_t pos = text.starts_with(utf8Bom) ? utf8Bom.size() : 0;
            while (pos < text.size()) {
                const size_t end = std::min(text.find('\n', pos), text.size());
                std::string_view line = text.substr(pos, end - pos);
                pos = end + 1;
                if (line.ends_with('\r'))
                    line.remove_suffix(1);
                if (line.starts_with("##"))
                    continue;
                const size_t eq = line.find('=');
                if (eq == std::string_view::npos)
                    continue;
                const std::string_view raw = line.substr(eq + 1);
                std::string value(raw.substr(0, raw.find("\t#")));
                for (const std::string_view token :
                     {std::string_view("~LINEBREAK~"), std::string_view("\\n")})
                    for (size_t at = value.find(token); at != std::string::npos;
                         at = value.find(token, at + 1))
                        value.replace(at, token.size(), "\n");
                add(std::string(line.substr(0, eq)), std::move(value));
            }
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
        detail::ForEachText(text, [&](std::string key, std::string value) {
            out.insert_or_assign(std::move(key), std::move(value));
        });
    }

    void Lang::Configure(const std::string& resourceRoot, const std::string& dataDir,
                         const std::string& language) {
        std::lock_guard lock(mutex);
        const uint32_t mounted = ServerPacks::Instance().Generation();
        const bool same = configured && root == resourceRoot && data == dataDir && configuredCode == language;
        if (same && packs == mounted)
            return;
        packs = mounted;
        if (!same || FilesChanged()) {
            configured = true;
            root = resourceRoot;
            data = dataDir;
            configuredCode = language;
            Load();
        }
        LoadPacks();
    }

    void Lang::Watch(const fs::path& path) {
        files.emplace_back(path, detail::WriteTime(path));
    }

    bool Lang::FilesChanged() const {
        return std::ranges::any_of(files, [](const auto& file) {
            return detail::WriteTime(file.first) != file.second;
        });
    }

    size_t Lang::LoadLocale(const std::string& locale, Layer game, Layer user) {
        size_t loaded = 0;
        std::string text;
        const auto addJson = [&] {
            std::unordered_map<std::string, std::string> parsed;
            if (!ParseJson(text, parsed)) {
                Log("lang", "Ignoring invalid translation catalog for {}", locale);
                return;
            }
            for (auto& [key, value] : parsed)
                strings.insert_or_assign(key, Text{std::move(value), game});
            ++loaded;
        };
        const auto read = [&](const fs::path& path) {
            Watch(path);
            return file::Read(path, text);
        };
        const auto addLang = [&](const fs::path& path, Layer layer) {
            if (!read(path))
                return;
            detail::ForEachText(text, [&](std::string key, std::string value) {
                strings.insert_or_assign(std::move(key), Text{std::move(value), layer});
            });
            ++loaded;
        };
        if (resources::Read("localization/" + locale + ".json", text))
            addJson();
        // A downloaded draft can contain English placeholders. Prefer native pack translations.
        if (!data.empty() && read(fs::path(data) / "lang" / (locale + ".json")))
            addJson();
        if (!root.empty())
            addLang(fs::path(root) / "texts" / (locale + ".lang"), game);
        if (!data.empty())
            addLang(fs::path(data) / "lang" / (locale + ".lang"), user);
        return loaded;
    }

    size_t Lang::LoadPackLocale(const std::string& locale, Layer layer) {
        size_t loaded = 0;
        std::string text;
        for (const std::string& directory : ServerPacks::Instance().Directories()) {
            if (!file::Read(fs::path(directory) / "texts" / (locale + ".lang"), text))
                continue;
            detail::ForEachText(text, [&](std::string key, std::string value) {
                const auto [it, added] = strings.try_emplace(key);
                Text& shown = it->second;
                if (added)
                    replaced.emplace_back(std::move(key), std::nullopt);
                else if (shown.layer > layer)
                    return;
                else if (shown.layer != Layer::EnglishPacks && shown.layer != Layer::LocalizedPacks)
                    replaced.emplace_back(std::move(key), std::move(shown));
                shown = {std::move(value), layer};
            });
            ++loaded;
        }
        return loaded;
    }

    void Lang::Load() {
        strings.clear();
        replaced.clear();
        files.clear();
        englishFiles = LoadLocale("en_US", Layer::English, Layer::EnglishUser);
        localizedFiles = 0;
        if (detail::IsLocale(configuredCode) && configuredCode != "en_US")
            localizedFiles = LoadLocale(configuredCode, Layer::Localized, Layer::LocalizedUser);
        LoadLanguages();
    }

    void Lang::LoadPacks() {
        for (auto& [key, text] : replaced) {
            if (text)
                strings[key] = std::move(*text);
            else
                strings.erase(key);
        }
        replaced.clear();
        code = detail::IsLocale(configuredCode) ? configuredCode : "en_US";
        size_t loaded = englishFiles + LoadPackLocale("en_US", Layer::EnglishPacks);
        if (code != "en_US") {
            const size_t localized = localizedFiles + LoadPackLocale(code, Layer::LocalizedPacks);
            loaded += localized;
            if (!localized && !root.empty()) {
                Log("lang", "No strings for {}, using en_US", code);
                code = "en_US";
            }
        }
        version++;
        Log("lang", "language {}: {} strings ({} file(s)), {} languages available", code, strings.size(),
            loaded, languages.size());
    }

    void Lang::LoadLanguages() {
        languages.clear();
        std::string text;
        if (!root.empty()) {
            const fs::path names = fs::path(root) / "texts" / "language_names.json";
            Watch(names);
            if (file::Read(names, text))
                detail::ParseLanguageNames(text, languages);
        }
        if (languages.empty())
            languages.push_back({"en_US", "English (United States)"});
        if (!data.empty()) {
            const fs::path folder = fs::path(data) / "lang";
            Watch(folder);
            std::error_code ec;
            const size_t installed = languages.size();
            for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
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
    }

    void Lang::LoadFromText(const std::string& primaryText, const std::string& fallbackText) {
        std::lock_guard lock(mutex);
        configured = false;
        strings.clear();
        replaced.clear();
        for (const std::string* text : {&fallbackText, &primaryText})
            detail::ForEachText(*text, [&](std::string key, std::string value) {
                strings.insert_or_assign(std::move(key), Text{std::move(value)});
            });
        version++;
    }

    bool Lang::Find(const std::string& key, std::string& out) const {
        std::shared_lock lock(mutex);
        const auto it = strings.find(key);
        if (it == strings.end())
            return false;
        out = it->second.value;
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
