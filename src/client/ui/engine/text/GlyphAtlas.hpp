#pragma once
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <vector>

namespace perlin::ui::engine::text {
    std::byte encodeFontDistance(float distance);
    struct AtlasGlyph {
        glm::vec4 mRect{};
        glm::vec4 mUv{};
        float mAdvance{};
        std::uint32_t mTexture{};
    };
    enum class GlyphUse {
        Demand,
        Warmup
    };
    class GlyphAtlas {
    public:
        GlyphAtlas(IUiJobs& jobs, IUiRenderBackend& backend);
        ~GlyphAtlas();
        GlyphAtlas(const GlyphAtlas&) = delete;
        GlyphAtlas& operator=(const GlyphAtlas&) = delete;
        void clear();
        bool collect();
        [[nodiscard]] bool hasWarmCapacity() const;
        [[nodiscard]] std::optional<std::uint32_t> texturePage(std::uint32_t word) const;
        std::optional<AtlasGlyph> request(
            std::shared_ptr<const content::FontData> fonts, const content::FontBinary& binary, char32_t code, float size,
            GlyphUse use = GlyphUse::Demand
        );

    private:
        using Key = std::tuple<const content::FontBinary*, char32_t, unsigned>;
        struct Result {
            AtlasGlyph mGlyph{};
            glm::uvec2 mSize{};
            unsigned mBucket{};
            std::vector<std::byte> mPixels{};
            bool mValid{};
        };
        struct Job {
            UiJobHandle mHandle{};
            std::shared_ptr<Result> mResult{};
            Key mKey{};
            bool mRetired{};
            GlyphUse mUse{};
        };
        struct Shelf {
            unsigned mX{};
            unsigned mY{};
            unsigned mRow{};
        };
        static constexpr unsigned AtlasSlices{ 32 };
        struct AtlasArray {
            UiTextureId mId{};
            std::array<Shelf, AtlasSlices> mShelves{};
            bool mWarmFull{};
        };
        static void generate(Result& result, const content::FontBinary& binary, char32_t code, unsigned bucket);
        bool upload(Result& result, GlyphUse use);
        IUiJobs& mJobs;
        IUiRenderBackend& mBackend;
        std::map<unsigned, AtlasArray> mArrays{};
        std::vector<Job> mPending{};
        std::map<Key, std::optional<AtlasGlyph>> mCache{};
    };
} // namespace perlin::ui::engine::text
