#pragma once
#include <atomic>
#include <filesystem>
#include <shared_mutex>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace perlin::i18n {
    struct LanguageInfo {
        std::string code;
        std::string name;
    };

    class Lang {
    public:
        static Lang& Get();

        void Configure(const std::string& resourceRoot, const std::string& dataDir,
                       const std::string& language);

        void Invalidate() {
            std::lock_guard lock(mutex);
            configured = false;
        }

        std::string Language() const {
            std::shared_lock lock(mutex);
            return code;
        }
        uint64_t Version() const {
            return version.load(std::memory_order_acquire);
        }

        bool Has(const std::string& key) const;
        bool Find(const std::string& key, std::string& out) const;
        std::string Tr(const std::string& key) const;
        std::string Tr(const std::string& key, const std::vector<std::string>& args) const;
        static std::string Format(const std::string& pattern, const std::vector<std::string>& args);

        std::vector<LanguageInfo> Languages() const;

        static bool ParseJson(const std::string& text, std::unordered_map<std::string, std::string>& out);
        static void Parse(const std::string& text, std::unordered_map<std::string, std::string>& out);
        void LoadFromText(const std::string& primary, const std::string& fallback = std::string());

    private:
        // A later layer replaces the texts of the earlier ones.
        enum class Layer : uint8_t {
            English,
            EnglishPacks,
            EnglishUser,
            Localized,
            LocalizedPacks,
            LocalizedUser
        };
        struct Text {
            std::string value;
            Layer layer = Layer::English;
        };

        void Load();
        size_t LoadLocale(const std::string& locale, Layer game, Layer user);
        void LoadPacks();
        size_t LoadPackLocale(const std::string& locale, Layer layer);
        void LoadLanguages();
        void Watch(const std::filesystem::path& path);
        bool FilesChanged() const;

        mutable std::shared_mutex mutex;
        std::string root, data, code = "en_US", configuredCode;
        std::unordered_map<std::string, Text> strings;
        // What the texts of the server packs replaced, or nothing for a new key.
        std::vector<std::pair<std::string, std::optional<Text>>> replaced;
        std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> files;
        size_t englishFiles = 0, localizedFiles = 0;
        std::vector<LanguageInfo> languages;
        std::atomic<uint64_t> version{1};
        uint32_t packs = 0;
        bool configured = false;
    };

    inline std::string Tr(const std::string& key) {
        return Lang::Get().Tr(key);
    }
    inline std::string Tr(const std::string& key, const std::vector<std::string>& args) {
        return Lang::Get().Tr(key, args);
    }
    inline std::string TrOr(const char* key, const char* fallback) {
        std::string value;
        if (!Lang::Get().Find(key, value) || value == key)
            return fallback;
        return value;
    }

    // Navigation labels have an ellipsis, but the destination title does not.
    inline std::string TrHeading(const char* key, const char* fallback) {
        auto text = TrOr(key, fallback);
        for (const auto suffix : {std::string_view("..."), std::string_view("…")}) {
            if (text.ends_with(suffix)) {
                text.resize(text.size() - suffix.size());
                break;
            }
        }
        return text;
    }
}
