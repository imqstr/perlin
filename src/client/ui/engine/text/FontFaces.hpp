#pragma once
#include "client/ui/engine/content/TextureRef.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/text/GlyphAtlas.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/vec4.hpp>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine::text {
    struct FontCode {
        char32_t mSource{};
        char32_t mValue{};
    };
    struct FaceGlyph {
        glm::vec4 mRect{};
        glm::vec4 mUv{};
        std::uint32_t mTexture{};
        float mAdvance{ 4.F };
        float mScale{ 1.F };
        float mInkScale{ 1 };
        bool mSmoothBitmap{};
        UiSample mMode{ UiSample::Bitmap };
        bool mBackend{};
        bool mAscii{};
        bool mIcon{};
        bool mOccupied{ true };
    };
    std::optional<unsigned> asciiCell(char32_t code);
    std::span<const char32_t> asciiSheet();
    bool iconCode(char32_t code);
    bool combiningCode(char32_t code);
    class FontFaces {
    public:
        FontFaces(IUiAssets& assets, IUiJobs& jobs, IUiRenderBackend& backend);
        void setFonts(std::shared_ptr<const content::FontData> fonts);
        void reset();
        static std::string_view slot(std::string_view name);
        content::FontMetrics metrics(std::string_view name) const;
        bool update();
        [[nodiscard]] char32_t remap(std::string_view name, char32_t code) const;
        [[nodiscard]] std::optional<std::uint32_t> texturePage(std::uint32_t word) const;
        FaceGlyph resolve(std::string_view face, std::string_view backup, FontCode code, bool wide, float size);
        std::shared_ptr<const content::FontData> mFonts{};
        std::string mLocale{};
        UiBehaviourSwitches mSwitches{};

    private:
        std::optional<FaceGlyph>
        named(std::string_view name, char32_t code, bool wide, float size, unsigned depth, unsigned& budget);
        float measurementScale(std::string_view name, char32_t code) const;
        std::optional<FaceGlyph> bitmap(std::string_view stem, unsigned cell, bool ascii, bool icon);
        std::optional<FaceGlyph> face(const content::FontFace& font, char32_t code, bool wide, float size);
        const content::FontAlias* alias(std::string_view name) const;
        const content::FontBinary* binary(std::string_view name) const;
        std::optional<content::TextureRef> texture(const content::FontPageKey& key);
        std::string localized(std::string_view stem) const;
        IUiAssets& mAssets;
        GlyphAtlas mAtlas;
        std::map<std::pair<std::string, std::uint32_t>, std::optional<content::TextureRef>> mPages{};
        bool mUntrackedPending{};
        std::vector<const content::FontBinary*> mWarmSources{};
        std::size_t mWarmFace{};
        char32_t mWarmCode{ 32 };
    };
} // namespace perlin::ui::engine::text
