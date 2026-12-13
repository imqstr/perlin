#pragma once
// Screen-stack driver for the JSON UI engine.
//
// Owns one EngineRuntime for the JSON screen stack: content publication from the
// mounted resource packs, screen push/pop, input routing and the per-frame
// update. Other code finds the runtime through EngineRuntimes::Slot::Screens,
// and the class is also directly constructible so a headless test (or a second
// viewport) can drive a stack without the rest of Perlin.

#include "client/ui/engine_host/EngineHost.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin {
    class RenderContext;
    class TexturePack;
} // namespace perlin

namespace perlin::ui {
    class UiAssets;
} // namespace perlin::ui

namespace perlin::ui::engine_host {
    // One engine runtime for the JSON screen stack. Owns content publication,
    // screen push/pop and per-frame update for a single viewport.
    class EngineScreens {
    public:
        // The client's image store and pack stack are injected; both must outlive
        // this object.
        EngineScreens(
            RenderContext& renderer, ::perlin::ui::UiAssets& images, ::perlin::TexturePack& packs,
            engine::UiBehaviourSwitches switches = {}
        );
        ~EngineScreens();
        EngineScreens(const EngineScreens&) = delete;
        EngineScreens& operator=(const EngineScreens&) = delete;

        // Rebuilds content from the mounted resource packs and publishes it at
        // the next frame boundary. Cheap to call once per pack generation.
        void reload();
        [[nodiscard]] bool hasContent() const;
        // Pushes an authored screen ("namespace.screen_name") driven by `data`.
        engine::UiScreenId push(std::string_view name, std::shared_ptr<EngineData> data);
        void pop(engine::UiScreenId id);
        void input(std::span<const engine::UiInputEvent> events);
        // extent: physical pixels; guiScale: physical pixels per GUI unit.
        void update(glm::uvec2 extent, float guiScale, double timeSeconds, float deltaSeconds);
        [[nodiscard]] std::size_t lastRunCount() const; // draw runs submitted last frame
        [[nodiscard]] EngineRuntime& runtime();

        // Diagnostics reported by the last content build (pack file errors the
        // document, font and language readers rejected).
        [[nodiscard]] const std::vector<std::string>& diagnostics() const {
            return mDiagnostics;
        }
        // Bitmap pages the font reader had decoded when the content was built.
        [[nodiscard]] const std::vector<std::string>& pagePaths() const {
            return mPagePaths;
        }
        [[nodiscard]] std::uint32_t contentGeneration() const {
            return mGeneration;
        }
        // Authored documents the last content build accepted, by pack path.
        [[nodiscard]] std::size_t documentCount() const {
            return mDocumentCount;
        }
        // True while this stack is the one published at EngineRuntimes::Screens.


    private:
        void buildRuntime();
        ::perlin::ui::UiAssets& mImages;
        ::perlin::TexturePack& mPacks;
        RenderContext& mRenderer;
        engine::UiBehaviourSwitches mSwitches{};
        // A runtime is rebuilt on every reload: its asset service decodes and
        // uploads textures for its own lifetime, and a pack change replaces those
        // files, so the old handles must go with it.
        std::unique_ptr<PerlinUiBackend> mBackend{};
        std::unique_ptr<EngineAssets> mAssets{};
        std::unique_ptr<EngineRuntime> mRuntime{};
        std::vector<std::string> mDiagnostics{};
        std::vector<std::string> mPagePaths{};
        std::uint32_t mGeneration{};
        std::size_t mDocumentCount{};
    };
} // namespace perlin::ui::engine_host
