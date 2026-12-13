#include "client/ui/engine_host/EngineScreens.hpp"

#include "client/systems/resources/TexturePack.hpp"
#include "client/systems/sprites/UiAssets.hpp"

#include <memory>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::ui::engine_host {
    EngineScreens::EngineScreens(
        RenderContext& renderer, ::perlin::ui::UiAssets& images, ::perlin::TexturePack& packs,
        engine::UiBehaviourSwitches switches
    )
        : mImages(images), mPacks(packs), mRenderer(renderer), mSwitches(switches) {
        this->buildRuntime();
    }
    void EngineScreens::buildRuntime() {
        EngineRuntime::Config config{};
        config.mSwitches = mSwitches;
        // The runtime is rebuilt per reload, so its backend and asset service are
        // recreated together: decoded pages and the draw buffers belong to the same
        // generation of pack files.
        mBackend = std::make_unique<PerlinUiBackend>(mRenderer);
        mAssets = std::make_unique<EngineAssets>(mRenderer, *mBackend, mImages);
        mRuntime = std::make_unique<EngineRuntime>(mRenderer, *mAssets, std::move(config));
        bindPerlinItemIcons(mRuntime->icons(), mImages, *mAssets);
        bindPerlinPreviews(mRuntime->previews(), mImages, *mAssets);
    }
    EngineScreens::~EngineScreens() = default;

    void EngineScreens::reload() {
        const auto layers = collectPackLayers(mPacks);
        const auto generation = static_cast<std::uint32_t>(mPacks.Generation());
        auto content = buildEngineContent(layers, generation, [this](std::string_view path, ::perlin::Texture& out) {
            return !path.empty() && mImages.Image(std::string(path), out);
        });
        mDiagnostics = content.mDiagnostics;
        mPagePaths = content.mPagePaths;
        mGeneration = content.mGeneration;
        mDocumentCount = content.mDocuments ? content.mDocuments->mByPath.size() : 0;
        this->buildRuntime();
        mRuntime->setContent(std::move(content));
    }

    bool EngineScreens::hasContent() const {
        return mRuntime != nullptr && mRuntime->hasContent();
    }
    engine::UiScreenId EngineScreens::push(std::string_view name, std::shared_ptr<EngineData> data) {
        if (!mRuntime || !data) return {};
        return mRuntime->push(name, std::move(data));
    }
    void EngineScreens::pop(engine::UiScreenId id) {
        if (mRuntime) mRuntime->pop(id);
    }
    void EngineScreens::input(std::span<const engine::UiInputEvent> events) {
        if (mRuntime) mRuntime->input(events);
    }
    void EngineScreens::update(glm::uvec2 extent, float guiScale, double timeSeconds, float deltaSeconds) {
        if (!mRuntime) return;
        engine::UiFrameInputs frame{};
        frame.mExtent = extent;
        frame.mGuiScale = guiScale > 0.f ? guiScale : 1.f;
        frame.mTimeSeconds = timeSeconds;
        frame.mDeltaSeconds = deltaSeconds;
        mRuntime->update(frame);
    }
    std::size_t EngineScreens::lastRunCount() const {
        return mRuntime ? mRuntime->lastRunCount() : 0;
    }
    EngineRuntime& EngineScreens::runtime() {
        return *mRuntime;
    }
} // namespace perlin::ui::engine_host
