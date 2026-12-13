#pragma once
// Drives Perlin's in-game HUD through the JSON UI engine.
//
// Perlin still builds its HUD with the old pipeline (Hud.cpp: EvaluateTree ->
// SceneEmitter -> UiBackend). This host adds a second, opt-in path: it owns an
// engine runtime for the HUD, publishes the pack content the engine reads,
// answers the HUD screen's '#' bindings from Perlin's HudState and presents the
// engine's own HudState snapshot each frame.
//
// PERLIN_ENGINE_HUD (1/on/true) enables it, once, at startup. With the flag off
// nothing here runs and the old HUD path is untouched.

#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine_host/EngineHost.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

namespace perlin {
    class RenderContext;
    class TexturePack;
}

namespace perlin::ui {
    class UiAssets;
    class UiData;
    struct HudState;
} // namespace perlin::ui

namespace perlin::ui::engine_host {
    // Answers the HUD screen's '#' bindings from Perlin's HUD snapshot and builds
    // the engine's own HudState for the custom renderers.
    class HudEngineData;

    class HudEngine {
    public:
        // The renderer, image store and pack stack are injected and must outlive
        // this object; nothing is looked up through a global.
        HudEngine(RenderContext& renderer, ::perlin::ui::UiAssets& images, ::perlin::TexturePack& packs);
        ~HudEngine();
        HudEngine(const HudEngine&) = delete;
        HudEngine& operator=(const HudEngine&) = delete;

        // Reads PERLIN_ENGINE_HUD once ("1", "on", "true"), memoised. False by
        // default so shipping behaviour never takes this path.
        static bool enabled();

        // Rebinds the renderer. The runtime is rebuilt because its backend is tied
        // to the renderer's texture storage.
        bool initialize(RenderContext& renderer);
        // Drops the engine-side HUD (runtime, screen, content, globals) but keeps
        // the renderer for the next initialize()/update().
        void reset();

        // Re-reads the mounted pack content (plus the base vanilla pack, which
        // collectPackLayers does not report) and publishes it to the engine.
        void reload();

        // Publishes a globals snapshot for every '$'-prefixed name found in the
        // document corpus, answered by the provider first and by Perlin's root
        // variables second. Rebuilt only when the corpus identity or the content
        // generation changed, and republished only when the values differ.
        void setGlobalsFrom(const UiData& provider, const engine::content::UiDocumentSet& documents);

        // Per frame. Pushes "hud.hud_screen" on the first call after a reload,
        // maps Perlin's snapshot onto the engine's and drives one engine frame.
        void update(const HudState& state, glm::uvec2 extent, float guiScale, double timeSeconds, float deltaSeconds);
        // Names the head-cache entry holding the local player as a paper doll. The
        // client renders it; the engine only draws the preview.
        void setPaperDollKey(std::string key) {
            if (mRuntime) mRuntime->previews().setDollKey(std::move(key));
            mDollKey = std::move(key);
        }
        // Presentation hook. The engine submits its draw records from its own
        // backend inside update(), so this only recovers a HUD screen that went
        // away underneath it (cleared runtime, popped screen).
        void render();
        void input(std::span<const engine::UiInputEvent> events);

        // True once content is published and the HUD screen is live.
        [[nodiscard]] bool active() const;
        [[nodiscard]] EngineRuntime* runtime() const;
        [[nodiscard]] std::vector<std::string> diagnostics() const;

    private:
        EngineRuntime* ensureRuntime();
        void scanDocuments(const engine::content::UiDocumentSet& documents);
        void diagnose(std::string text);

        RenderContext* mRenderer{};
        ::perlin::ui::UiAssets& mImages;
        ::perlin::TexturePack& mPacks;
        std::unique_ptr<PerlinUiBackend> mBackend{};
        std::unique_ptr<EngineAssets> mAssets{};
        std::unique_ptr<EngineRuntime> mRuntime{};
        std::string mDollKey{};
        engine::UiScreenId mScreen{};
        bool mPushed{};
        bool mReloaded{};
        std::uint32_t mContentGeneration{};
        std::shared_ptr<const engine::content::UiDocumentSet> mDocuments{};
        std::shared_ptr<HudEngineData> mData{};
        std::shared_ptr<const engine::UiGlobalVariables> mGlobals{};
        // Cheap signatures of the corpus the names and globals were built from.
        const engine::content::UiDocumentSet* mScanned{};
        std::uint32_t mScannedGeneration{};
        const engine::content::UiDocumentSet* mGlobalsDocuments{};
        std::uint32_t mGlobalsGeneration{};
        std::vector<std::string> mBindingNames{};
        std::vector<std::string> mGlobalNames{};
        std::vector<std::string> mDiagnostics{};
    };
} // namespace perlin::ui::engine_host
