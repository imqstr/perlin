// End-to-end headless smoke test for the JSON UI engine.
//
// Mounts a real resource pack through Perlin's pack loader, publishes the
// authored `ui/*.json` content through the engine host bridge and drives an
// authored screen for a few frames against a recording RenderContext. The test
// passes when the screen builds, at least one frame submits draw runs and the
// content readers stayed within their diagnostic budget.
//
// Machines without a Bedrock pack skip (exit 0) instead of failing.
#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/resources/TexturePack.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/ui/engine_host/EngineScreens.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
    int gFailed = 0;

    void Check(bool ok, const char* what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL %s\n", what);
            ++gFailed;
        }
    }

    // RenderContext is GPU backed. This records the UI submit stream instead so
    // the engine's draw runs can be counted without a window or a device.
    class RecordingRenderer final : public perlin::RenderContext {
    public:
        bool Initialize(perlin::RenderSurface&, const perlin::Options&) override {
            return true;
        }
        void Shutdown() override {}
        void BeginFrame(const perlin::FrameParams&) override {}
        bool EndFrame() override {
            return true;
        }
        void RequestScreenshot(const std::string&) override {}
        void UploadCrosshair(const perlin::Texture&) override {}
        void DrawHudCursor(float, float, float, float) override {}
        void UploadSkyTextures(const perlin::Texture&, const perlin::Texture&, const perlin::Texture&) override {}
        void UploadAtlas(const std::uint8_t*, int, int) override {}
        void UpdateAtlasRegion(int, const std::uint8_t*) override {}
        std::uint32_t UiCreateTexture(int, int, const std::uint8_t*, bool, bool) override {
            return ++mNextId;
        }
        void UiDestroyTexture(std::uint32_t) override {}
        bool UiUpdateTexture(std::uint32_t, int, int, int, int, const std::uint8_t*, int) override {
            return true;
        }
        std::uint32_t
        UiCreateMesh(const perlin::UiVertex*, std::uint32_t, const std::uint32_t*, std::uint32_t) override {
            return ++mNextId;
        }
        void UiDestroyMesh(std::uint32_t) override {}
        void UiSubmit(perlin::UiLayer layer, const perlin::UiDraw& draw) override {
            ++mSubmits;
            mLastLayer = layer;
            mLastDraw = draw;
            mHasDraw = true;
        }
        void FramebufferSize(int& width, int& height) const override {
            width = 1280;
            height = 720;
        }
        void UpdateChunkMesh(int, int, const perlin::Tessellator&, std::uint64_t) override {}
        void RemoveChunkMesh(int, int) override {}
        void ClearChunkMeshes() override {}
        void DrawChunkMeshes(const perlin::Frustum&, float, float) override {}

        void beginFrame() {
            mSubmits = 0;
            mHasDraw = false;
        }
        [[nodiscard]] std::size_t submits() const {
            return mSubmits;
        }
        [[nodiscard]] bool hasDraw() const {
            return mHasDraw;
        }
        [[nodiscard]] const perlin::UiDraw& lastDraw() const {
            return mLastDraw;
        }
        [[nodiscard]] perlin::UiLayer lastLayer() const {
            return mLastLayer;
        }

    private:
        std::uint32_t mNextId{};
        std::size_t mSubmits{};
        bool mHasDraw{};
        perlin::UiLayer mLastLayer{ perlin::UiLayer::Gui };
        perlin::UiDraw mLastDraw{};
    };

    // A screen's data provider. An authored screen has to lay out from its own
    // defaults when the host answers nothing, so this provider answers nothing.
    class EmptyData final : public perlin::ui::engine_host::EngineData {
    public:
        bool global(std::string_view, perlin::ui::engine::UiValue&) const override {
            return false;
        }
    };

    struct PackDir {
        std::string mParent{};
        std::string mName{};
        std::string mPath{};
    };

    std::optional<PackDir> findPack() {
        std::vector<std::string> candidates;
        if (const char* env = std::getenv("PERLIN_ENGINE_TEST_PACK"); env && *env) candidates.emplace_back(env);
        candidates.emplace_back("/home/qstr/.local/share/Perlin/bedrock-samples/repo/resource_pack");
        for (const auto& candidate : candidates) {
            std::error_code ec;
            const std::filesystem::path path = std::filesystem::path(candidate).lexically_normal();
            if (!std::filesystem::is_directory(path, ec)) continue;
            PackDir out;
            out.mPath = path.generic_string();
            out.mParent = path.parent_path().generic_string();
            out.mName = path.filename().generic_string();
            if (out.mName.empty() || out.mParent.empty()) continue;
            return out;
        }
        return std::nullopt;
    }
} // namespace

int main() {
    namespace host = perlin::ui::engine_host;

    const auto pack = findPack();
    if (!pack) {
        std::printf("SKIP: no pack\n");
        return 0;
    }
    std::printf("[engine_ui] pack: %s\n", pack->mPath.c_str());

    std::string error;
    // Open takes the parent directory and the pack name relative to it.
    if (!perlin::TexturePack::Instance().Open(pack->mParent, pack->mName, error)) {
        std::fprintf(stderr, "FAIL open pack: %s\n", error.c_str());
        return 1;
    }
    Check(perlin::TexturePack::Instance().Active(), "the pack mounts as an active texture layer");
    // Image decoding for the draw runs goes through UiAssets; point its vanilla
    // fallback at the same pack so sprite sheets resolve.
    perlin::ui::UiAssets::Instance().Configure(pack->mPath, nullptr);

    RecordingRenderer renderer;
    host::EngineScreens screens(renderer, perlin::ui::UiAssets::Instance(), perlin::TexturePack::Instance());

    screens.reload();
    std::printf(
        "[engine_ui] content: %u generation, %zu document(s), %zu diagnostic(s), %zu font page(s)\n",
        screens.contentGeneration(), screens.documentCount(), screens.diagnostics().size(),
        screens.pagePaths().size()
    );
    Check(screens.documentCount() > 10, "the pack's ui/*.json documents were ingested");
    for (const auto& line : screens.diagnostics()) std::printf("[engine_ui] diag: %s\n", line.c_str());

    Check(screens.hasContent(), "content built from the pack");
    Check(screens.diagnostics().size() < 32, "the content builders reported fewer than 32 diagnostics");

    // The screen name is "namespace.file_stem"; a screen that does not exist
    // still pushes, so each candidate is judged by whether its frame draws.
    static constexpr std::string_view kCandidates[] = {
        "hud.hud_screen",                       "pause.pause_screen",
        "server_form.third_party_server_screen", "chest.small_chest_screen",
        "start.start_screen",                   "title.title_screen",
    };

    double time = 0.0;
    const auto frame = [&]() {
        renderer.beginFrame();
        time += 0.016;
        screens.update({ 1280, 720 }, 2.0f, time, 0.016f);
        return renderer.submits();
    };

    std::string chosen;
    std::size_t runs = 0;
    std::size_t drawnFrames = 0;
    for (const auto candidate : kCandidates) {
        const auto id = screens.push(candidate, std::make_shared<EmptyData>());
        if (static_cast<std::uint32_t>(id) == 0) {
            std::printf("[engine_ui] %.*s: push rejected\n", static_cast<int>(candidate.size()), candidate.data());
            continue;
        }
        const auto first = frame();
        std::printf(
            "[engine_ui] %.*s: %zu draw run(s) on its first frame\n", static_cast<int>(candidate.size()),
            candidate.data(), first
        );
        if (first) {
            chosen = std::string(candidate);
            runs = first;
            drawnFrames = 1;
            break;
        }
        // A screen that draws nothing is popped again; the next frame retires it.
        screens.pop(id);
        (void)frame();
    }

    if (!chosen.empty()) {
        for (int number = 2; number <= 3; ++number) {
            const auto submitted = frame();
            std::printf("[engine_ui] %s frame %d: %zu draw run(s)\n", chosen.c_str(), number, submitted);
            runs = std::max(runs, submitted);
            if (submitted) ++drawnFrames;
        }
    }

    std::printf(
        "[engine_ui] authored screen: %s, %zu draw run(s) peak, %zu frame(s) with draws\n",
        chosen.empty() ? "<none>" : chosen.c_str(), runs, drawnFrames
    );
    Check(!chosen.empty(), "an authored screen from the pack built");
    Check(drawnFrames > 0 && runs > 0, "at least one frame submitted a draw run");
    Check(renderer.hasDraw() && renderer.lastDraw().mesh != 0, "the last submit carried a mesh");
    Check(renderer.hasDraw() && renderer.lastDraw().texture != 0, "the last submit carried a texture");
    Check(renderer.hasDraw() && renderer.lastLayer() == perlin::UiLayer::Gui, "draw runs go to the GUI layer");

    if (gFailed) {
        std::fprintf(stderr, "%d check(s) failed\n", gFailed);
        return 1;
    }
    std::printf("[engine_ui] PASS\n");
    return 0;
}
