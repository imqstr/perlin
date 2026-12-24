#include "client/systems/config/UiExperiments.hpp"
#include "client/ui/TenFont.hpp"

#include "client/systems/text/McFont.hpp"
#include "client/systems/resources/ThemeFontCache.hpp"

#include <stb_truetype.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>
#include "util/Log.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"

namespace perlin::ui {
    namespace fs = std::filesystem;

    struct TenFont::Impl {
        std::vector<unsigned char> data;
        stbtt_fontinfo info{};
        float ascent = 0, descent = 0;
        // Immutable after publication. Negative marks a missing glyph; bitmap fallback
        // remains dynamic so resource-pack font changes are still respected.
        std::array<float, 0x180> advances{};

        void MeasureGlyphs();
    };

    namespace {

        constexpr uint32_t kFirstPrintable = 32;
        constexpr int kMaxPageEm = 160;

        void CollectInstalledFonts(const fs::path& base, int depth, std::vector<fs::path>& out) {
            std::error_code ec;
            if (depth < 0 || !fs::is_directory(base, ec))
                return;
            const fs::path candidate = base / "resource_packs" / "vanilla" / "font" / "minecraft-ten.ttf";
            if (fs::is_regular_file(candidate, ec)) {
                out.push_back(candidate);
                return;
            }
            for (fs::directory_iterator it(base, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec))
                if (it->is_directory(ec))
                    CollectInstalledFonts(it->path(), depth - 1, out);
        }

        std::vector<fs::path> Candidates(FontKind kind) {
            std::vector<fs::path> out;
            const fs::path data(paths::DataDir()), exe(paths::ExeDir());
            if (kind != FontKind::Ten) {
                for (const auto& root : {data, exe}) {
                    out.push_back(root / "font" / ThemeFontFile(kind));
                    out.push_back(root / ThemeFontFile(kind));
                }
                out.push_back(themefonts::CachePath(data, kind));
                return out;
            }
            if (const char* env = std::getenv("PERLIN_TEN_FONT"); env && *env)
                out.emplace_back(env);
            for (const auto& root : {data, exe, data / "bedrock-samples" / "repo" / "resource_pack"}) {
                if (!root.empty()) {
                    out.push_back(root / "font" / "minecraft-ten.ttf");
                    out.push_back(root / "minecraft-ten.ttf");
                    out.push_back(root / "font" / ThemeFontFile(kind));
                }
            }
            std::vector<fs::path> found;
            if (const char* root = std::getenv("PERLIN_BEDROCK_ROOT"); root && *root)
                CollectInstalledFonts(root, 3, found);
#if defined(_WIN32)
            // New Xbox app installs and legacy Store packages. No elevated access
            // or ACL changes: only search directories the current user can read.
            if (const char* drive = std::getenv("SystemDrive"); drive && *drive) {
                const fs::path root(std::string(drive) + "/");
                CollectInstalledFonts(root / "XboxGames" / "Minecraft for Windows", 3, found);
                CollectInstalledFonts(root / "XboxGames" / "Minecraft", 3, found);
            }
            if (const char* pf = std::getenv("ProgramFiles"); pf && *pf) {
                const fs::path apps = fs::path(pf) / "WindowsApps";
                std::error_code ec;
                for (fs::directory_iterator it(apps, fs::directory_options::skip_permission_denied, ec), end;
                     !ec && it != end; it.increment(ec)) {
                    const auto name = it->path().filename().string();
                    if (name.starts_with("Microsoft.MinecraftUWP_") ||
                        name.starts_with("Microsoft.MinecraftWindowsBeta_"))
                        CollectInstalledFonts(it->path(), 3, found);
                }
            }
#endif
            if (const char* home = std::getenv("HOME"); home && *home) {
                const fs::path h(home);
                CollectInstalledFonts(h / ".local/share/bedrock-on-linux/games", 4, found);
                CollectInstalledFonts(h / ".local/share/mcpelauncher/versions", 3, found);
                CollectInstalledFonts(h / ".var/app/io.mrarm.mcpelauncher/data/mcpelauncher/versions", 3,
                                      found);
            }
            std::ranges::sort(found, [](const fs::path& a, const fs::path& b) {
                return a.string() > b.string();
            });
            out.insert(out.end(), found.begin(), found.end());
            out.push_back(themefonts::CachePath(data, kind));
            return out;
        }

        float BitmapAdvance(uint32_t codepoint, const TenFont& font, float scale) {
            return McFont::Instance().Get(codepoint).advance * font.Em(scale) / 8.0f;
        }

        std::atomic<uint32_t> fontRevision{0};
    }

    void TenFont::Impl::MeasureGlyphs() {
        int fontAscent = 0, fontDescent = 0, gap = 0;
        stbtt_GetFontVMetrics(&info, &fontAscent, &fontDescent, &gap);
        const float em = 1.0f / stbtt_ScaleForMappingEmToPixels(&info, 1.0f);
        if (em > 0.0f) {
            ascent = static_cast<float>(fontAscent) / em;
            descent = static_cast<float>(-fontDescent) / em;
        }
        advances.fill(-1.f);
        if (em > 0.0f) {
            for (uint32_t cp = kFirstPrintable; cp < advances.size(); ++cp) {
                const int glyph = stbtt_FindGlyphIndex(&info, static_cast<int>(cp));
                if (!glyph)
                    continue;
                int advance = 0, bearing = 0;
                stbtt_GetGlyphHMetrics(&info, glyph, &advance, &bearing);
                advances[cp] = static_cast<float>(advance) / em;
            }
        }
    }

    bool IsTenFontType(const std::string& fontType) {
        return ParseFontKind(fontType) == FontKind::Ten;
    }

    TenFont& TenFont::Instance(FontKind kind) {
        static TenFont ten(FontKind::Ten), seven(FontKind::Seven), five(FontKind::Five);
        if (kind == FontKind::Seven)
            return seven;
        if (kind == FontKind::Five)
            return five;
        return ten;
    }

    FontKind TenFont::Resolve(FontKind kind) {
        if (kind == FontKind::Bitmap)
            return kind;
        auto& font = Instance(kind);
        font.EnsureLoaded();
        return font.Available() ? kind : FontKind::Bitmap;
    }

    void TenFont::ReloadMissing() {
        // Invoked on the render thread after the download worker publishes a complete cache file.
        for (auto kind : kThemeFonts) {
            auto& font = Instance(kind);
            std::lock_guard lock(font.mutex);
            if (!font.ready && font.attempted) {
                font.attempted = false;
                font.LoadLocked();
            }
        }
    }

    uint32_t TenFont::Revision() {
        return fontRevision.load(std::memory_order_acquire);
    }

    void TenFont::PreparePage(int guiScale) {
        auto& font = Instance();
        if (font.Load())
            font.PageFor(static_cast<int>(font.Em(1)) * guiScale);
    }

    bool TenFont::PagePrepared(int guiScale) {
        const auto& font = Instance();
        return !font.Available() || font.FindPage(static_cast<int>(font.Em(1)) * guiScale);
    }

    bool TenFont::Load() {
        std::lock_guard lock(mutex);
        return LoadLocked();
    }

    void TenFont::EnsureLoaded() {
        if (attempted.load(std::memory_order_acquire))
            return;
        std::lock_guard lock(mutex);
        LoadLocked();
    }

    bool TenFont::LoadLocked() {
        if (ready || attempted.load(std::memory_order_acquire))
            return ready;
        for (const fs::path& p : Candidates(kind)) {
            std::error_code ec;
            const auto bytes = fs::file_size(p, ec);
            if (ec || bytes < themefonts::kMinFontBytes || bytes > themefonts::kMaxFontBytes)
                continue;
            std::ifstream in(p, std::ios::binary);
            if (!in)
                continue;
            auto loaded = std::make_shared<Impl>();
            file::ReadRest(in, loaded->data);
            if (loaded->data.size() < themefonts::kMinFontBytes)
                continue;
            if (p == themefonts::CachePath(paths::DataDir(), kind) &&
                !themefonts::ValidTrueType(std::string_view(
                    reinterpret_cast<const char*>(loaded->data.data()), loaded->data.size())))
                continue;
            const int offset = stbtt_GetFontOffsetForIndex(loaded->data.data(), 0);
            if (offset < 0 || !stbtt_InitFont(&loaded->info, loaded->data.data(), offset))
                continue;
            loaded->MeasureGlyphs();
            impl = std::move(loaded);
            path = p.string();
            ready.store(true, std::memory_order_release);
            attempted.store(true, std::memory_order_release);
            ++fontRevision;
            Log("ui", "{} font loaded: {}", FontFamily(kind), path);
            return true;
        }
        attempted.store(true, std::memory_order_release);
        Log("ui", "{} unavailable; using bitmap fallback until the font is available", FontFamily(kind));
        return false;
    }

    float TenFont::Ascent(float scale) const {
        return impl ? impl->ascent * Em(scale) : 0.0f;
    }
    float TenFont::Descent(float scale) const {
        return impl ? impl->descent * Em(scale) : 0.0f;
    }

    float TenFont::CellHeight(float scale) const {
        const float cell = (Ascent(scale) + Descent(scale)) * 64.0f / 63.0f;
        return cell > 0.0f ? cell : LineHeight(scale);
    }

    float TenFont::XHeight(float scale) const {
        if (!impl)
            return 0.0f;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (!stbtt_GetCodepointBox(&impl->info, 'x', &x0, &y0, &x1, &y1))
            return 0.0f;
        return static_cast<float>(y1 - y0) * stbtt_ScaleForMappingEmToPixels(&impl->info, Em(scale));
    }

    float TenFont::Advance(uint32_t cp, float scale) const {
        if (!impl)
            return 0.0f;
        if (cp >= impl->advances.size() || impl->advances[cp] < 0.f)
            return BitmapAdvance(cp, *this, scale);
        return impl->advances[cp] * Em(scale);
    }

    float TenFont::Width(std::string_view utf8, float scale) const {
        float width = 0.0f;
        size_t i = 0;
        bool skip = false;
        while (i < utf8.size()) {
            uint32_t cp = 0;
            if (!McFont::Next(utf8, i, cp) || cp == 0)
                break;

            if (skip) {
                skip = false;
                continue;
            }
            if (cp == 0xA7) {
                skip = true;
                continue;
            }
            float adv = Advance(cp, scale);

            if (adv == 0.0f && cp != ' ')
                adv = BitmapAdvance(cp, *this, scale);
            width += adv;
        }
        return width;
    }

    const TenFont::Page* TenFont::FindPage(int emPx) const {
        std::lock_guard lock(mutex);
        const auto it = pages.find(emPx);
        return it == pages.end() ? nullptr : it->second.get();
    }

    const TenFont::Page* TenFont::PageFor(int emPx) {
        if (!impl || emPx <= 0)
            return nullptr;
        emPx = std::min(emPx, kMaxPageEm);
        {
            std::lock_guard lock(mutex);
            if (const auto it = pages.find(emPx); it != pages.end())
                return it->second.get();
        }
        auto page = std::make_unique<Page>();
        page->emPx = emPx;
        // Preserve partial coverage at the contour, but narrow the gray fringe on Five's small strokes.
        const bool sharpen = kind == FontKind::Five && UiExperiments() && emPx <= 40;
        const float scale = stbtt_ScaleForMappingEmToPixels(&impl->info, static_cast<float>(emPx));

        std::vector<uint32_t> codepoints;
        for (uint32_t cp = kFirstPrintable; cp < impl->advances.size(); cp++)
            if (impl->advances[cp] >= 0.f)
                codepoints.push_back(cp);

        struct Raster {
            uint32_t cp;
            int x0, y0, w, h;
            std::vector<unsigned char> alpha;
        };
        std::vector<Raster> rasters;
        int cellW = 1, cellH = 1;
        for (uint32_t cp : codepoints) {
            Raster raster{cp, 0, 0, 0, 0, {}};
            int x1 = 0, y1 = 0;
            stbtt_GetCodepointBitmapBox(&impl->info, static_cast<int>(cp), scale, scale, &raster.x0,
                                        &raster.y0, &x1, &y1);
            raster.w = std::max(0, x1 - raster.x0);
            raster.h = std::max(0, y1 - raster.y0);
            if (raster.w > 0 && raster.h > 0) {
                raster.alpha.resize(static_cast<size_t>(raster.w) * static_cast<size_t>(raster.h));
                stbtt_MakeCodepointBitmap(&impl->info, raster.alpha.data(), raster.w, raster.h, raster.w,
                                          scale, scale, static_cast<int>(cp));
            }
            cellW = std::max(cellW, raster.w + 2);
            cellH = std::max(cellH, raster.h + 2);
            rasters.push_back(std::move(raster));
        }
        const int across =
            std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(rasters.size())))));
        page->width = across * cellW;
        page->height = ((static_cast<int>(rasters.size()) + across - 1) / across) * cellH;
        page->height = std::max(page->height, 1);
        page->rgba.assign(static_cast<size_t>(page->width) * static_cast<size_t>(page->height) * 4, 0);
        for (size_t i = 0; i < rasters.size(); i++) {
            const Raster& raster = rasters[i];
            const int cx = static_cast<int>(i % static_cast<size_t>(across)) * cellW + 1;
            const int cy = static_cast<int>(i / static_cast<size_t>(across)) * cellH + 1;
            for (int y = 0; y < raster.h; y++)
                for (int x = 0; x < raster.w; x++) {
                    const unsigned char alpha =
                        raster.alpha[static_cast<size_t>(y) * static_cast<size_t>(raster.w) +
                                     static_cast<size_t>(x)];
                    uint8_t* px =
                        &page->rgba[(static_cast<size_t>(cy + y) * static_cast<size_t>(page->width) +
                                     static_cast<size_t>(cx + x)) *
                                    4];
                    px[0] = px[1] = px[2] = 255;
                    px[3] = sharpen ? static_cast<uint8_t>(std::clamp(3 * int(alpha) - 224, 0, 255)) : alpha;
                }
            Glyph glyph;
            glyph.x = raster.x0;
            glyph.y = raster.y0;
            glyph.w = raster.w;
            glyph.h = raster.h;
            glyph.u0 = static_cast<float>(cx) / static_cast<float>(page->width);
            glyph.v0 = static_cast<float>(cy) / static_cast<float>(page->height);
            glyph.u1 = static_cast<float>(cx + raster.w) / static_cast<float>(page->width);
            glyph.v1 = static_cast<float>(cy + raster.h) / static_cast<float>(page->height);
            page->glyphs.emplace(raster.cp, glyph);
        }
        std::lock_guard lock(mutex);
        auto& slot = pages[emPx];
        if (!slot) {
            page->version = ++pageVersion;
            slot = std::move(page);
        }
        return slot.get();
    }
}
