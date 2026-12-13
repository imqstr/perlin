#include "client/ui/engine_host/EngineHost.hpp"

#include "client/systems/gfx/RenderContext.hpp"

#include <optional>
#include <string_view>
#include <utility>

namespace perlin::ui::engine_host {

    // ---------------------------------------------------------------- runtime

    EngineRuntime::EngineRuntime(RenderContext& renderer, engine::IUiAssets& assets, Config config)
        : mSwitches(config.mSwitches), mBackend(renderer), mAssets(assets) {
        mServices.emplace(engine::UiServices{ mAssets, mJobs, mSounds, mEvents, mPreviews, mIcons, mBackend });
        mSystem = std::make_unique<engine::UiSystem>(*mServices, mSwitches);
        mGlobals = std::make_shared<engine::UiGlobalVariables>(std::move(config.mGlobals));
    }
    EngineRuntime::~EngineRuntime() = default;
    void EngineRuntime::setContent(EngineContent content) {
        engine::UiContentSet set;
        set.mDocuments = std::move(content.mDocuments);
        set.mFonts = std::move(content.mFonts);
        set.mStrings = std::move(content.mStrings);
        mGeneration = content.mGeneration;
        mHasContent = static_cast<bool>(set.mDocuments);
        this->mSystem->setContent(std::move(set));
    }
    engine::UiScreenId EngineRuntime::push(std::string_view name, std::shared_ptr<EngineData> data) {
        if (!data) return {};
        // An unauthored name would push a screen that builds nothing, so it is
        // reported as a failure instead of handing back a live-looking id. A push
        // may legitimately precede content publication, so the name is only
        // validated once a generation is live.
        if (this->mSystem->contentPublished() && !this->mSystem->hasScreen(name)) return {};
        auto logic = std::make_unique<EngineScreenLogic>(std::move(data), std::string(name));
        return this->mSystem->pushScreen(name, std::move(logic));
    }
    void EngineRuntime::pop(engine::UiScreenId screen) {
        this->mSystem->popScreen(screen);
    }
    void EngineRuntime::input(std::span<const engine::UiInputEvent> events) {
        this->mSystem->input(events);
    }
    void EngineRuntime::update(const engine::UiFrameInputs& frame) {
        this->mJobs.drain();
        engine::UiFrameInputs inputs = frame;
        inputs.mGlobals = mGlobals;
        this->mSystem->update(inputs);
    }
    void EngineRuntime::setGlobals(std::shared_ptr<const engine::UiGlobalVariables> globals) {
        mGlobals = globals ? std::move(globals) : std::make_shared<engine::UiGlobalVariables>();
    }
    void EngineRuntime::setTextEnvironment(std::shared_ptr<const engine::UiTextEnvironment> text) {
        auto globals = std::make_shared<engine::UiGlobalVariables>(
            mGlobals ? *mGlobals : engine::UiGlobalVariables{}
        );
        globals->mText = std::move(text);
        mGlobals = std::move(globals);
    }
} // namespace perlin::ui::engine_host
