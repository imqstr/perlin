#pragma once
#include "client/ui/engine/content/TextureRef.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/UiEvents.hpp"
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include <functional>
#include <glm/vec2.hpp>
#include <optional>
#include <string_view>
#include "client/ui/engine/util/UniqueFunction.hpp"
namespace perlin::ui::engine {
    struct UiTextureInfo {
        UiTextureHandle mHandle{};
        glm::uvec2 mSize{};
        std::optional<NineSlice> mNineSlice{};
        UiAssetStatus mStatus{};
    };
    class IUiAssets {
    public:
        virtual ~IUiAssets() = default;
        [[nodiscard]] virtual UiTextureInfo texture(std::string_view path) = 0;
        [[nodiscard]] virtual std::optional<content::TextureRef> fontPage(const content::FontPageKey& key) = 0;
    };
    class IUiJobs {
    public:
        virtual ~IUiJobs() = default;
        [[nodiscard]] virtual UiJobHandle submit(UniqueFunction<void()> work) = 0;
        [[nodiscard]] virtual bool done(UiJobHandle job) const = 0;
    };
    class IUiSoundSink {
    public:
        virtual ~IUiSoundSink() = default;
        virtual void play(std::string_view name, float volume, float pitch) = 0;
    };
    struct UiServices {
        IUiAssets& mAssets;
        IUiJobs& mJobs;
        IUiSoundSink& mSounds;
        IUiEventSink& mEvents;
        IPreviewRenderService& mPreviews;
        IItemIconService& mItemIcons;
        IUiRenderBackend& mBackend;
    };
} // namespace perlin::ui::engine
