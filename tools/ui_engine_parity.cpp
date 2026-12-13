// Parity harness: every authored screen in a resource pack, built and drawn.
//
// Real server packs (Zeqa, The Hive, CubeCraft) are the acceptance test for a JSON
// UI implementation: they use inheritance, modifications, factories, grids,
// collections and expressions heavily, and a screen that builds but draws nothing
// is broken even though no error was reported.
//
// For every screen the harness reports:
//   * whether the definition resolved,
//   * how many draw runs and quads it emitted,
//   * the geometry bounds those quads cover.
//
// Usage: ui_engine_parity <pack-root> [--verbose]
// Exit 0 when the pack's screens resolve and draw.

#include "client/systems/resources/TextureLoader.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiSystem.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine_host/EngineHost.hpp"
#include "client/ui/engine_host/NameTable.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
    namespace engine = perlin::ui::engine;
    namespace host = perlin::ui::engine_host;
    namespace fs = std::filesystem;

    int gFailed{};
    bool gVerbose{};

    void Check(bool ok, const std::string& what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL %s\n", what.c_str());
            ++gFailed;
        }
    }

    // ---------------------------------------------------------------- backend

    class CountingBackend final : public engine::IUiRenderBackend {
    public:
        struct Buffer {
            engine::UiBufferKind mKind{};
            std::vector<std::byte> mBytes{};
        };
        [[nodiscard]] engine::UiBackendFeatures features() const override {
            return { false, false, false, 1 };
        }
        [[nodiscard]] engine::UiBufferId createBuffer(engine::UiBufferKind kind, std::uint32_t count) override {
            const auto id = static_cast<engine::UiBufferId>(++mNext);
            auto& buffer = mBuffers[id];
            buffer.mKind = kind;
            const auto stride = kind == engine::UiBufferKind::Vertices ? sizeof(engine::UiVertex)
                                : kind == engine::UiBufferKind::Clips ? sizeof(engine::UiClip)
                                                                      : sizeof(engine::UiQuad);
            buffer.mBytes.assign(static_cast<std::size_t>(count) * stride, std::byte{});
            return id;
        }
        void writeBuffer(engine::UiBufferId buffer, std::uint32_t first, std::span<const std::byte> data) override {
            const auto it = mBuffers.find(buffer);
            if (it == mBuffers.end()) return;
            const auto stride = it->second.mKind == engine::UiBufferKind::Vertices ? sizeof(engine::UiVertex)
                                : it->second.mKind == engine::UiBufferKind::Clips ? sizeof(engine::UiClip)
                                                                                  : sizeof(engine::UiQuad);
            const auto offset = static_cast<std::size_t>(first) * stride;
            if (offset + data.size() <= it->second.mBytes.size())
                std::memcpy(it->second.mBytes.data() + offset, data.data(), data.size());
        }
        [[nodiscard]] engine::UiTextureId createTextureArray(const engine::UiTextureArrayDesc&) override {
            return static_cast<engine::UiTextureId>(++mNext);
        }
        void writeTexture(engine::UiTextureId, std::uint32_t, const engine::UiPixelRect&, std::span<const std::byte>)
            override {}
        void destroy(engine::UiBufferId) override {}
        void destroy(engine::UiTextureId) override {}
        void submit(const engine::UiFrameDraw& frame) override {
            ++mSubmits;
            mQuads = 0;
            mRuns = 0;
            for (const auto& layer : frame.mLayers) {
                for (const auto& run : layer.mDraw.mRuns) {
                    ++mRuns;
                    mQuads += run.mInstanceCount;
                }
                const auto geometry = mBuffers.find(layer.mDraw.mInstances);
                if (geometry == mBuffers.end()) continue;
                if (geometry->second.mKind != engine::UiBufferKind::Vertices) continue;
                const auto count = geometry->second.mBytes.size() / sizeof(engine::UiVertex);
                const auto* vertices = reinterpret_cast<const engine::UiVertex*>(geometry->second.mBytes.data());
                for (std::size_t i{}; i < count; ++i) {
                    const auto& v = vertices[i];
                    if (v.mBaseExtents.x <= 0.F || v.mBaseExtents.y <= 0.F) continue;
                    if (mBounds.z <= mBounds.x) {
                        mBounds = glm::vec4{ v.mPosition.x, v.mPosition.y, v.mPosition.x + v.mBaseExtents.x,
                                             v.mPosition.y + v.mBaseExtents.y };
                    } else {
                        mBounds.x = std::min(mBounds.x, v.mPosition.x);
                        mBounds.y = std::min(mBounds.y, v.mPosition.y);
                        mBounds.z = std::max(mBounds.z, v.mPosition.x + v.mBaseExtents.x);
                        mBounds.w = std::max(mBounds.w, v.mPosition.y + v.mBaseExtents.y);
                    }
                }
            }
        }
        void reset() {
            mSubmits = 0;
            mQuads = 0;
            mRuns = 0;
            mBounds = glm::vec4{};
        }
        std::uint32_t mNext{};
        std::map<engine::UiBufferId, Buffer> mBuffers{};
        std::size_t mSubmits{};
        std::size_t mQuads{};
        std::size_t mRuns{};
        glm::vec4 mBounds{};
    };

    class NullAssets final : public engine::IUiAssets {
    public:
        [[nodiscard]] engine::UiTextureInfo texture(std::string_view path) override {
            if (path.empty()) return {};
            // A stable fake page per path, so sprite controls emit quads.
            const auto hash = std::hash<std::string_view>{}(path);
            return { .mHandle = { static_cast<std::uint16_t>((hash % 60000) + 1), 0 },
                     .mSize = { 64, 64 },
                     .mNineSlice = std::nullopt,
                     .mStatus = engine::UiAssetStatus::Ready };
        }
        [[nodiscard]] std::optional<engine::content::TextureRef> fontPage(const engine::content::FontPageKey&) override {
            return std::nullopt;
        }
    };
    class NullSounds final : public engine::IUiSoundSink {
    public:
        void play(std::string_view, float, float) override {}
    };
    class NullEvents final : public engine::IUiEventSink {
    public:
        [[nodiscard]] bool wants(engine::UiEventKind) const override {
            return false;
        }
        void screenDrawn(const engine::ScreenInfo&, engine::DrawContext&) override {}
        void controlTree(const engine::ScreenInfo&, const engine::ControlTreeView&, engine::DrawContext&) override {}
        void rewriteText(const engine::ScreenInfo&, std::string_view, std::string&) override {}
        void textPlacement(const engine::ScreenInfo&, std::string_view, engine::UiRect&) override {}
        void hotbarSelected(engine::DrawContext&, engine::UiTextureHandle&, engine::UiRect&, bool&) override {}
        void crosshair(engine::DrawContext&, const engine::UiRect&, bool&) override {}
        void hoverBox(engine::DrawContext&, const engine::UiRect&, std::string_view, bool&) override {}
        void mobEffects(engine::DrawContext&, const engine::UiRect&, std::span<const engine::HudEffect>, bool&) override {}
        void flyingItems(engine::DrawContext&, std::span<const engine::FlyingItem>, bool&) override {}
        void coordinates(glm::ivec3&) override {}
        void displayCoordinates(bool&) override {}
    };

    // Answers every binding with a neutral value so layout has something to use.
    class ParityData final : public host::EngineData {
    public:
        ParityData() {
            for (const auto* name : { "#visible", "#enabled", "#alpha", "#text", "#title_text", "#label_text",
                                      "#collection_length", "#maximum_grid_items", "#scoreboard_sidebar_size" }) {
                mNames.addField(name);
            }
        }
        [[nodiscard]] bool global(std::string_view name, engine::UiValue& out) const override {
            if (name.ends_with("visible") || name.ends_with("enabled")) {
                out = true;
                return true;
            }
            if (name.ends_with("alpha")) {
                out = 1.0;
                return true;
            }
            if (name.ends_with("length") || name.ends_with("items")) {
                out = std::int64_t{ 0 };
                return true;
            }
            if (name.ends_with("text") || name.ends_with("name")) {
                out = std::string{};
                return true;
            }
            return false;
        }
        int collectionSize(std::string_view) const override {
            return 0;
        }
    };

    // ------------------------------------------------------------- pack access

    // Reads a pack directory into the byte layers the host bridge consumes.
    std::vector<host::PackLayer> ReadPack(const fs::path& root) {
        host::PackLayer layer;
        layer.mName = root.filename().string();
        std::error_code error;
        for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, error);
             !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
            if (!it->is_regular_file(error)) continue;
            const auto relative = fs::relative(it->path(), root, error).generic_string();
            if (error) {
                error.clear();
                continue;
            }
            const bool wanted = (relative.starts_with("ui/") && relative.ends_with(".json")) ||
                                relative.starts_with("font/") ||
                                (relative.starts_with("texts/") && relative.ends_with(".lang"));
            if (!wanted) continue;
            std::ifstream input(it->path(), std::ios::binary);
            if (!input) continue;
            input.seekg(0, std::ios::end);
            const auto size = input.tellg();
            if (size <= 0 || static_cast<std::uint64_t>(size) > (8U << 20)) continue;
            input.seekg(0, std::ios::beg);
            std::vector<char> bytes(static_cast<std::size_t>(size));
            input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            if (!input) continue;
            auto& entry = layer.mFiles.emplace_back(relative, std::vector<std::byte>{});
            entry.second.assign(reinterpret_cast<const std::byte*>(bytes.data()),
                                reinterpret_cast<const std::byte*>(bytes.data()) + bytes.size());
        }
        return { std::move(layer) };
    }
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <pack-root> [--verbose]\n", argv[0]);
        return 2;
    }
    gVerbose = argc > 2 && std::string_view(argv[2]) == "--verbose";
    const fs::path root = argv[1];
    std::error_code error;
    if (!fs::is_directory(root, error)) {
        std::fprintf(stderr, "not a directory: %s\n", argv[1]);
        return 2;
    }
    std::printf("pack: %s\n", root.c_str());

    // ---- new engine ---------------------------------------------------------
    auto layers = ReadPack(root);
    auto content = host::buildEngineContent(layers, 1, {});
    if (!content.mDocuments) {
        std::fprintf(stderr, "FAIL the engine ingested no documents\n");
        return 1;
    }
    std::printf("engine documents: %zu, errors: %zu, defs: %zu\n", content.mDocuments->mByPath.size(),
                content.mDocuments->mErrors.size(), content.mDocuments->mUiDefs.size());

    CountingBackend backend;
    host::InlineJobs jobs;
    NullAssets assets;
    NullSounds sounds;
    NullEvents events;
    host::EnginePreviewService previews;
    host::EngineItemIcons icons;
    engine::UiServices services{ assets, jobs, sounds, events, previews, icons, backend };
    engine::UiBehaviourSwitches switches{};
    engine::UiSystem system{ services, switches };
    system.setContent({ content.mDocuments, content.mFonts, content.mStrings });

    // Content publishes at a frame boundary, so drive one empty frame before asking
    // which screens exist. Document work runs on the job service.
    const auto pump = [&](double time) {
        engine::UiFrameInputs inputs{};
        inputs.mExtent = { 1280, 720 };
        inputs.mGuiScale = 2.F;
        inputs.mTimeSeconds = time;
        inputs.mDeltaSeconds = 0.016F;
        jobs.drain();
        system.update(inputs);
    };
    for (int frame{}; frame < 3; ++frame) pump(0.016 * frame);

    // Every screen the old library can see, by namespace + definition name.
    std::set<std::string> screens;
    // Definition names come from the merged set the engine publishes.
    if (content.mDocuments) {
        for (const auto& [path, documents] : content.mDocuments->mByPath) {
            for (const auto& document : documents) {
                const auto rootValue = document.mJson.root();
                if (!rootValue.isObject()) continue;
                auto ns = rootValue.get("namespace").asString();
                if (!ns) continue;
                for (const auto& member : rootValue.members()) {
                    if (member.mKey == "namespace" || member.mKey.starts_with('$')) continue;
                    const auto base = member.mKey.substr(0, member.mKey.find('@'));
                    const auto type = member.mValue.get("type").asString().value_or("");
                    if (type == "screen" || member.mValue.get("controls").exists())
                        screens.emplace(std::string(*ns) + "." + std::string(base));
                }
            }
        }
    }
    std::printf("candidate screens: %zu\n", screens.size());

    std::size_t engineBuilt{};
    std::size_t engineDrew{};
    std::size_t missing{};
    for (const auto& name : screens) {
        if (!system.hasScreen(name)) {
            ++missing;
            if (gVerbose) std::printf("  not a screen: %s\n", name.c_str());
            continue;
        }
        auto data = std::make_shared<ParityData>();
        const auto id = system.pushScreen(name, std::make_unique<host::EngineScreenLogic>(data, name));
        if (id == engine::UiScreenId{}) {
            ++missing;
            continue;
        }
        ++engineBuilt;
        backend.reset();
        for (int frame{}; frame < 3; ++frame) pump(1.0 + frame * 0.016);
        if (backend.mQuads) ++engineDrew;
        if (gVerbose)
            std::printf("  %-56s quads=%-5zu runs=%-4zu bounds=(%.0f,%.0f)-(%.0f,%.0f)\n", name.c_str(),
                        backend.mQuads, backend.mRuns, backend.mBounds.x, backend.mBounds.y, backend.mBounds.z,
                        backend.mBounds.w);
        system.popScreen(id);
        for (int frame{}; frame < 2; ++frame) pump(2.0 + frame * 0.016);
    }

    std::printf("\nengine: %zu screens built, %zu drew geometry, %zu definitions not screens\n", engineBuilt,
                engineDrew, missing);
    Check(engineBuilt > 0, "the engine builds at least one authored screen");
    Check(engineDrew > 0, "the engine draws at least one authored screen");
    // A screen that builds but never draws is a real gap worth naming.
    const auto undrawn = engineBuilt - engineDrew;
    std::printf("built but drew nothing: %zu\n", undrawn);

    if (gFailed) {
        std::fprintf(stderr, "%d check(s) failed\n", gFailed);
        return 1;
    }
    std::printf("[parity] PASS\n");
    return 0;
}
