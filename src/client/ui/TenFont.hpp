#pragma once
#include "client/systems/resources/FontKind.hpp"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::ui {
    class TenFont {
    public:
        static constexpr float kEm = 10.0f;

        explicit TenFont(FontKind kind = FontKind::Ten) : kind(kind) {}
        static TenFont& Instance(FontKind kind = FontKind::Ten);
        static FontKind Resolve(FontKind kind);
        static void ReloadMissing();
        static uint32_t Revision();
        // Rasterizes the normal size glyphs for a GUI scale, so that their first use does not have to.
        static void PreparePage(int guiScale);
        // Whether they are ready. Without the font there is nothing to prepare.
        static bool PagePrepared(int guiScale);

        bool Load();

        void EnsureLoaded();
        bool Available() const {
            return ready;
        }
        const std::string& Path() const {
            return path;
        }

        float Em(float scale) const {
            return FontEm(kind) * scale;
        }
        float Ascent(float scale) const;
        float Descent(float scale) const;
        float XHeight(float scale) const;
        float LineHeight(float scale) const {
            return 9.0f * scale;
        }
        // The height Bedrock gives a line of this font in JSON UI: its glyph cell, which spans
        // the font's ascent and descent (rasterized into 63 of 64 texel rows).
        float CellHeight(float scale) const;
        float Advance(uint32_t cp, float scale) const;
        float Width(std::string_view utf8, float scale) const;

        struct Glyph {
            float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
            int x = 0, y = 0, w = 0, h = 0;
        };

        struct Page {
            int emPx = 0;
            int width = 0, height = 0;
            uint32_t version = 0;
            std::vector<uint8_t> rgba;
            std::unordered_map<uint32_t, Glyph> glyphs;
        };
        const Page* PageFor(int emPx);
        const Page* FindPage(int emPx) const;

    private:
        const FontKind kind;
        struct Impl;
        bool LoadLocked();
        std::shared_ptr<Impl> impl;
        std::string path;
        std::atomic<bool> ready{false};
        std::atomic<bool> attempted{false};

        mutable std::mutex mutex;
        std::unordered_map<int, std::unique_ptr<Page>> pages;
        uint32_t pageVersion = 0;
    };

    bool IsTenFontType(const std::string& fontType);
}
