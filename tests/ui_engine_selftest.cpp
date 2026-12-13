// End-to-end test for the JSON UI engine.
//
// The engine is dependency free apart from GLM, so this test drives the whole
// path — content ingestion, definition merge, control construction, binding,
// layout and draw-run submission — from an authored pack held in memory. No
// window, GPU or resource directory is involved: a recording backend and a stub
// asset service stand in for the host.
//
// Checked properties:
//   * namespaced definitions with inheritance resolve into one screen,
//   * binds produce geometry without any controller-supplied layout,
//   * a static screen submits a nonempty run and repeats it without rewriting,
//   * a bound value change re-lays-out and changes the submitted geometry,
//   * an authored `"visible": "#name"` shorthand is a controller binding exactly
//     like the explicit `bindings` array form, and flipping either one removes
//     and restores that control's quads without defeating retention,
//   * clip bounds reach the backend as a clip table entry,
//   * popping the screen stops it submitting,
//   * texture-array creation and slice writes are addressable.

#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiSystem.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine_host/EngineHost.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <glm/packing.hpp>

namespace {
    using namespace perlin::ui::engine;
    using perlin::ui::engine_host::EngineData;
    using perlin::ui::engine_host::EngineItemIcons;
    using perlin::ui::engine_host::EnginePreviewService;
    using perlin::ui::engine_host::EngineScreenLogic;
    using perlin::ui::engine_host::EngineSoundSink;
    using perlin::ui::engine_host::InlineJobs;

    int gFailed{};
    void Check(bool ok, const char* what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL %s\n", what);
            ++gFailed;
        }
    }

    std::size_t wireStride(UiBufferKind kind) {
        switch (kind) {
        case UiBufferKind::Instances:
            return sizeof(UiQuad);
        case UiBufferKind::Vertices:
            return sizeof(UiVertex);
        case UiBufferKind::Clips:
            return sizeof(UiClip);
        case UiBufferKind::Animations:
            return sizeof(UiAnimationSlot);
        }
        return sizeof(UiQuad);
    }

    // Records the backend calls the engine makes so a frame can be inspected
    // without a GPU. Buffers keep their contents, so the submitted records are
    // recovered exactly as a real backend would decode them.
    class RecordingBackend final : public IUiRenderBackend {
    public:
        struct Buffer {
            UiBufferKind mKind{};
            std::vector<std::byte> mBytes{};
        };
        struct Layer {
            UiLayerKind mKind{};
            UiScreenId mScreen{};
            std::size_t mRuns{};
        };
        struct Write {
            UiTextureId mTexture{};
            std::uint32_t mSlice{};
            UiPixelRect mRect{};
            std::size_t mBytes{};
        };

        [[nodiscard]] UiBackendFeatures features() const override {
            return { .mBindlessTextures = false,
                     .mGpuAnimation = false,
                     .mGpuQuadExpansion = false,
                     .mBoundPageLimit = 1 };
        }
        [[nodiscard]] UiBufferId createBuffer(UiBufferKind kind, std::uint32_t count) override {
            const auto id = static_cast<UiBufferId>(++mNext);
            auto& buffer = mBuffers[id];
            buffer.mKind = kind;
            buffer.mBytes.assign(static_cast<std::size_t>(count) * wireStride(kind), std::byte{});
            return id;
        }
        void writeBuffer(UiBufferId buffer, std::uint32_t first, std::span<const std::byte> data) override {
            const auto it = mBuffers.find(buffer);
            if (it == mBuffers.end()) return;
            const auto offset = static_cast<std::size_t>(first) * wireStride(it->second.mKind);
            if (offset > it->second.mBytes.size() || data.size() > it->second.mBytes.size() - offset) return;
            std::memcpy(it->second.mBytes.data() + offset, data.data(), data.size());
            ++mWrites;
        }
        [[nodiscard]] UiTextureId createTextureArray(const UiTextureArrayDesc& desc) override {
            const auto id = static_cast<UiTextureId>(++mNext);
            mArrays[id] = desc;
            return id;
        }
        void writeTexture(
            UiTextureId texture, std::uint32_t slice, const UiPixelRect& rect, std::span<const std::byte> pixels
        ) override {
            mWritten.push_back({ texture, slice, rect, pixels.size() });
        }
        void destroy(UiBufferId buffer) override {
            mBuffers.erase(buffer);
        }
        void destroy(UiTextureId texture) override {
            mArrays.erase(texture);
        }
        void submit(const UiFrameDraw& frame) override {
            ++mSubmits;
            mExtent = frame.mExtent;
            mScale = frame.mGuiScale;
            mLayers.clear();
            mRuns = 0;
            mQuads.clear();
            mClips.clear();
            for (const auto& layer : frame.mLayers) {
                mLayers.push_back({ layer.mKind, layer.mScreenId, layer.mDraw.mRuns.size() });
                // The buffer keeps elements past the submitted range from earlier
                // frames, exactly like a real backend, so decode only what the runs
                // draw. Otherwise a control that stopped emitting would still show
                // up in its stale tail.
                const auto geometry = mBuffers.find(layer.mDraw.mInstances);
                const auto clips = mBuffers.find(layer.mDraw.mClips);
                if (clips != mBuffers.end()) {
                    const auto count = clips->second.mBytes.size() / sizeof(UiClip);
                    const auto* table = reinterpret_cast<const UiClip*>(clips->second.mBytes.data());
                    for (std::size_t i{}; i < count; ++i) mClips.push_back(table[i]);
                }
                if (geometry == mBuffers.end()) continue;
                const bool vertices = geometry->second.mKind == UiBufferKind::Vertices;
                const auto stride = vertices ? sizeof(UiVertex) : sizeof(UiQuad);
                const auto count = geometry->second.mBytes.size() / stride;
                for (const auto& run : layer.mDraw.mRuns) {
                    mRuns += run.mInstanceCount;
                    const std::size_t expansion = vertices ? 4 : 1;
                    const std::size_t first = static_cast<std::size_t>(run.mFirstInstance) * expansion;
                    const std::size_t last = first + static_cast<std::size_t>(run.mInstanceCount) * expansion;
                    if (last > count) continue;
                    for (std::size_t i = first; i < last; i += expansion) {
                        if (vertices) {
                            // One record per expanded quad: the first vertex carries
                            // the origin and the quad extent.
                            const auto* vertex = reinterpret_cast<const UiVertex*>(geometry->second.mBytes.data()) + i;
                            UiQuad quad{};
                            quad.mRect = { vertex->mPosition.x, vertex->mPosition.y,
                                           vertex->mBaseExtents.x, vertex->mBaseExtents.y };
                            quad.mColor = vertex->mColor;
                            quad.mTexture = vertex->mTexture;
                            quad.mClip = vertex->mClip;
                            quad.mAnimation = vertex->mAnimation;
                            quad.mFlags = vertex->mFlags;
                            mQuads.push_back(quad);
                        } else {
                            const auto* quads = reinterpret_cast<const UiQuad*>(geometry->second.mBytes.data());
                            mQuads.push_back(quads[i]);
                        }
                    }
                }
            }
        }

        // Bounding box of every submitted quad with positive area, in GUI units.
        [[nodiscard]] glm::vec4 bounds() const {
            glm::vec4 out{ std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                           std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest() };
            for (const auto& quad : mQuads) {
                if (quad.mRect.z <= 0.F || quad.mRect.w <= 0.F) continue;
                out.x = std::min(out.x, quad.mRect.x);
                out.y = std::min(out.y, quad.mRect.y);
                out.z = std::max(out.z, quad.mRect.x + quad.mRect.z);
                out.w = std::max(out.w, quad.mRect.y + quad.mRect.w);
            }
            return out;
        }

        // Number of submitted quads carrying one exact tint. A control with a
        // unique colour can be followed through frames without depending on where
        // layout happened to round it.
        [[nodiscard]] std::size_t tinted(std::uint32_t color) const {
            std::size_t out{};
            for (const auto& quad : mQuads)
                if (quad.mRect.z > 0.F && quad.mRect.w > 0.F && quad.mColor == color) ++out;
            return out;
        }

        std::uint32_t mNext{};
        std::map<UiBufferId, Buffer> mBuffers{};
        std::map<UiTextureId, UiTextureArrayDesc> mArrays{};
        std::vector<Write> mWritten{};
        std::vector<Layer> mLayers{};
        std::vector<UiQuad> mQuads{};
        std::vector<UiClip> mClips{};
        std::size_t mSubmits{};
        std::size_t mWrites{};
        std::size_t mRuns{};
        glm::uvec2 mExtent{};
        float mScale{};
    };

    // A texture that is always ready, so sprite controls emit quads without a
    // resource pack.
    class StubAssets final : public IUiAssets {
    public:
        [[nodiscard]] UiTextureInfo texture(std::string_view path) override {
            if (path.empty()) return {};
            ++mLookups;
            return { .mHandle = { 1, 0 },
                     .mSize = { 64, 64 },
                     .mNineSlice = std::nullopt,
                     .mStatus = UiAssetStatus::Ready };
        }
        [[nodiscard]] std::optional<content::TextureRef> fontPage(const content::FontPageKey&) override {
            return std::nullopt;
        }
        std::size_t mLookups{};
    };

    class NullSounds final : public IUiSoundSink {
    public:
        void play(std::string_view, float, float) override {
            ++mPlayed;
        }
        std::size_t mPlayed{};
    };

    class NullEvents final : public IUiEventSink {
    public:
        [[nodiscard]] bool wants(UiEventKind) const override {
            return false;
        }
        void screenDrawn(const ScreenInfo&, DrawContext&) override {}
        void controlTree(const ScreenInfo&, const ControlTreeView&, DrawContext&) override {}
        void rewriteText(const ScreenInfo&, std::string_view, std::string&) override {}
        void textPlacement(const ScreenInfo&, std::string_view, UiRect&) override {}
        void hotbarSelected(DrawContext&, UiTextureHandle&, UiRect&, bool&) override {}
        void crosshair(DrawContext&, const UiRect&, bool&) override {}
        void hoverBox(DrawContext&, const UiRect&, std::string_view, bool&) override {}
        void mobEffects(DrawContext&, const UiRect&, std::span<const HudEffect>, bool&) override {}
        void flyingItems(DrawContext&, std::span<const FlyingItem>, bool&) override {}
        void coordinates(glm::ivec3&) override {}
        void displayCoordinates(bool&) override {}
    };

    // The controller behind the test screen. The name table mirrors what an
    // integration fills from the parsed corpus so hashes resolve to spellings.
    class Logic final : public EngineData {
    public:
        Logic() {
            mNames.addField("#shown");
            mNames.addField("#label");
            mNames.addField("#badge_shown");
        }
        [[nodiscard]] bool global(std::string_view name, UiValue& out) const override {
            ++mReads;
            if (name == "#shown" || name == "shown") {
                ++mShownReads;
                out = mShown;
                return true;
            }
            if (name == "#badge_shown" || name == "badge_shown") {
                ++mBadgeReads;
                out = mBadgeShown;
                return true;
            }
            if (name == "#label") {
                out = mLabel;
                return true;
            }
            return false;
        }
        bool mShown{ true };
        bool mBadgeShown{ true };
        mutable std::size_t mReads{};
        mutable std::size_t mShownReads{};
        mutable std::size_t mBadgeReads{};
        std::string mLabel{ "first" };
    };

    std::span<const std::byte> bytes(std::string_view text) {
        return std::as_bytes(std::span{ text.data(), text.size() });
    }

    // Inheritance, a bound size, a clipped child that overflows its parent, a
    // label and a control whose visibility is authored as a bare `#` shorthand:
    // the shapes most authored screens rely on.
    constexpr std::string_view kScreen = R"({
      "namespace": "selftest",
      "base_panel": {
        "type": "panel",
        "size": [ 40, 20 ],
        "layer": 2,
        "controls": [
          { "inner@common.strip": { "anchor_from": "top_left", "anchor_to": "top_left" } }
        ]
      },
      "root": {
        "type": "screen",
        "controls": [
          { "panel@selftest.base_panel": { "offset": [ 4, 6 ] } },
          { "clipped": {
              "type": "panel",
              "size": [ 30, 30 ],
              "offset": [ 50, 10 ],
              "clips_children": true,
              "controls": [ { "overflow": { "type": "image", "texture": "textures/ui/x", "size": [ 80, 80 ] } } ]
          } },
          { "badge@common.badge": { "offset": [ 70, 30 ] } },
          { "label": { "type": "label", "text": "#label" } },
          { "grad": { "type": "custom", "renderer": "gradient_renderer", "size": [ 20, 10 ],
                      "color1": [ 1, 0, 0, 1 ], "color2": [ 0, 1, 0, 1 ] } }
        ]
      }
    })";

    // Definitions the screen extends. The strip spells its binding out in the
    // explicit `bindings` array, the badge uses the vanilla shorthand
    // `"visible": "#badge_shown"`. Both must reach the controller the same way.
    constexpr std::string_view kCommon = R"({
      "namespace": "common",
      "strip": {
        "type": "image",
        "texture": "textures/ui/y",
        "size": [ 20, 20 ],
        "color": [ 0, 1, 0, 1 ],
        "bindings": [ { "binding_type": "global", "binding_name": "#shown",
                         "binding_name_override": "visible", "binding_condition": "always" } ],
        "layer": 1
      },
      "badge": {
        "type": "image",
        "texture": "textures/ui/z",
        "size": [ 12, 12 ],
        "color": [ 1, 0, 1, 1 ],
        "visible": "#badge_shown",
        "layer": 1
      }
    })";
} // namespace

int main() {
    // Content ------------------------------------------------------------------
    const std::array files{
        content::UiPackFile{ "ui/_ui_defs.json", bytes(R"({"ui_defs":["ui/selftest.json","ui/common.json"]})") },
        content::UiPackFile{ "ui/selftest.json", bytes(kScreen) },
        content::UiPackFile{ "ui/common.json", bytes(kCommon) },
    };
    const std::array packs{ content::UiPackInput{ 0, files } };
    auto documents = std::make_shared<content::UiDocumentSet>(content::buildUiDocumentSet(packs));
    Check(documents->mErrors.empty(), "the authored pack parses without errors");
    Check(documents->mUiDefs.size() == 2, "the ui_defs manifest lists both documents");

    // Host services ------------------------------------------------------------
    RecordingBackend backend;
    InlineJobs jobs;
    StubAssets assets;
    NullSounds sounds;
    NullEvents events;
    EnginePreviewService previews;
    EngineItemIcons icons;
    UiServices services{ assets, jobs, sounds, events, previews, icons, backend };
    UiBehaviourSwitches switches{};
    UiSystem system{ services, switches };
    system.setContent({ .mDocuments = documents, .mFonts = nullptr, .mStrings = nullptr });

    auto logic = std::make_shared<Logic>();
    auto id = system.pushScreen("selftest.root", std::make_unique<EngineScreenLogic>(logic, "selftest.root"));
    Check(id != UiScreenId{}, "the screen pushes");

    auto frame = [&](double time) {
        UiFrameInputs inputs{};
        inputs.mExtent = { 320, 180 };
        inputs.mGuiScale = 2.F;
        inputs.mTimeSeconds = time;
        inputs.mDeltaSeconds = 0.016F;
        // Document work runs on the job service; drain it before the frame the way
        // EngineRuntime does.
        jobs.drain();
        system.update(inputs);
    };

    frame(1.0);
    Check(backend.mSubmits == 1, "one frame submits once");
    Check(backend.mExtent == glm::uvec2(320, 180), "the backend receives the frame extent");
    Check(backend.mScale == 2.F, "the backend receives the GUI scale");
    Check(!backend.mQuads.empty(), "the screen emits geometry");
    Check(backend.mRuns > 0, "the frame carries at least one run");
    const auto peakQuads = backend.mQuads.size();
    const auto peakClips = backend.mClips.size();
    const auto peakRuns = backend.mRuns;

    bool sawScreenLayer = false;
    for (const auto& layer : backend.mLayers)
        if (layer.mKind == UiLayerKind::Screen && layer.mScreen == id) sawScreenLayer = true;
    Check(sawScreenLayer, "the screen layer is submitted for this screen");

    // Clipping ----------------------------------------------------------------
    Check(!backend.mClips.empty(), "a clipping control produces a clip entry");
    if (!backend.mClips.empty()) {
        const auto& clip = backend.mClips.front().mBounds;
        Check(clip.z > clip.x && clip.w > clip.y, "the clip rectangle has positive extent");
    }
    bool clipped{};
    for (const auto& quad : backend.mQuads)
        if (quad.mClip != 0) clipped = true;
    Check(clipped, "children reference the clip table");

    // Solid fills --------------------------------------------------------------
    // A gradient carries colour in its vertices and no texture page. The backend
    // must still submit it (with a white texel), not drop it as an unresolved page.
    bool sawSolid{};
    for (const auto& quad : backend.mQuads)
        if ((quad.mFlags & SampleMask) == static_cast<std::uint32_t>(UiSample::Solid)) sawSolid = true;
    Check(sawSolid, "a gradient control emits a solid quad");
    Check(backend.mSubmits == 1, "solid fills do not add a submit of their own");

    // Retention ---------------------------------------------------------------
    const auto staticQuads = backend.mQuads.size();
    const auto staticWrites = backend.mWrites;
    frame(1.016);
    Check(backend.mSubmits == 2, "the second frame submits once");
    Check(backend.mQuads.size() == staticQuads, "static geometry is retained, not rebuilt");
    Check(backend.mWrites == staticWrites, "a static frame rewrites no buffer");

    // Bindings ----------------------------------------------------------------
    // A global binding is consulted every frame and its value is applied to the
    // control. An always-conditioned binding is re-read on every frame, which is
    // what a live HUD relies on.
    const auto readsAfterTwo = logic->mReads;
    frame(1.032);
    Check(readsAfterTwo >= 1 && logic->mReads > readsAfterTwo, "an always-conditioned binding is re-read each frame");

    // Shorthand property binding (G2) ------------------------------------------
    // The badge authors `"visible": "#badge_shown"` with no bindings array. That
    // shorthand has to compile into the same controller binding the explicit
    // array form produces, so the provider is asked for it on every frame.
    const auto stripTint = glm::packUnorm4x8(glm::vec4{ 0.F, 1.F, 0.F, 1.F });
    const auto badgeTint = glm::packUnorm4x8(glm::vec4{ 1.F, 0.F, 1.F, 1.F });
    Check(logic->mBadgeReads > 0, "the \"visible\": \"#badge_shown\" shorthand is read by the controller");
    const auto badgeReadsBefore = logic->mBadgeReads;
    frame(1.048);
    Check(logic->mBadgeReads > badgeReadsBefore, "an always-conditioned shorthand binding is re-read each frame");
    Check(backend.tinted(stripTint) == 1, "the explicit-binding control submits its quad");
    Check(backend.tinted(badgeTint) == 1, "the shorthand-bound control submits its quad");

    // Visibility flips (G1) ----------------------------------------------------
    // A binding that writes `visible` has to invalidate the control's cached
    // geometry: nothing while false, the same geometry back when it flips to true.
    const auto visibleQuads = backend.mQuads.size();
    logic->mShown = false;
    frame(1.064);
    Check(backend.tinted(stripTint) == 0, "an explicit visibility binding removes the control's quads");
    Check(backend.tinted(badgeTint) == 1, "a control whose binding did not change keeps its quads");
    Check(backend.mQuads.size() + 1 == visibleQuads, "the hidden control contributes nothing to the batch");
    const auto hiddenWrites = backend.mWrites;
    frame(1.080);
    Check(backend.mWrites == hiddenWrites, "the frame after a visibility change rewrites no buffer");

    logic->mShown = true;
    frame(1.096);
    Check(backend.tinted(stripTint) == 1, "flipping visibility back restores the control's quads");
    Check(backend.mQuads.size() == visibleQuads, "the restored frame carries the same quads as before");
    const auto restoredWrites = backend.mWrites;
    frame(1.112);
    Check(backend.mWrites == restoredWrites, "two identical frames write no buffers");

    // One badge quad captured before the flip, so the restored frame can be
    // compared against exactly what was hidden.
    const auto badgeQuad = [&]() -> std::optional<UiQuad> {
        for (const auto& quad : backend.mQuads)
            if (quad.mColor == badgeTint && quad.mRect.z > 0.F && quad.mRect.w > 0.F) return quad;
        return std::nullopt;
    }();
    Check(badgeQuad.has_value(), "the shorthand-bound control emits a quad to compare");

    logic->mBadgeShown = false;
    frame(1.128);
    const auto hiddenBadgeQuads = backend.tinted(badgeTint);
    Check(hiddenBadgeQuads == 0, "the shorthand visibility binding removes the control's quads");
    Check(backend.tinted(stripTint) == 1, "the explicit-binding control is unaffected");
    const auto badgeHiddenWrites = backend.mWrites;
    logic->mBadgeShown = true;
    frame(1.144);
    Check(backend.tinted(badgeTint) == 1, "flipping the shorthand binding back restores its quads");
    Check(backend.mWrites > badgeHiddenWrites, "the restore frame rewrites the geometry it brings back");
    if (badgeQuad) {
        bool same{};
        for (const auto& quad : backend.mQuads)
            if (quad.mColor == badgeTint && quad.mRect == badgeQuad->mRect) same = true;
        Check(same, "the restored quad occupies the same rectangle as before");
    }
    const auto finalWrites = backend.mWrites;
    frame(1.160);
    Check(backend.mWrites == finalWrites, "two identical frames after a shorthand flip write no buffers");

    // Pop ---------------------------------------------------------------------
    system.popScreen(id);
    frame(1.176);
    bool screenLayer{};
    for (const auto& layer : backend.mLayers)
        if (layer.mKind == UiLayerKind::Screen && layer.mScreen == id) screenLayer = true;
    Check(!screenLayer, "a popped screen stops submitting its layer");

    // Texture array plumbing --------------------------------------------------
    const std::vector<std::byte> pixels(16 * 16 * 4, std::byte{ 0xFF });
    const auto array = backend.createTextureArray({ { 16, 16 }, 2, UiPixelFormat::Rgba8 });
    Check(array != UiTextureId{}, "a texture array can be created");
    backend.writeTexture(array, 1, { { 0, 0 }, { 4, 4 } }, pixels);
    Check(!backend.mWritten.empty(), "a texture slice write is recorded");
    Check(backend.mWritten.front().mSlice == 1, "the write targets the requested slice");
    backend.destroy(array);

    if (gFailed) {
        std::fprintf(stderr, "%d check(s) failed\n", gFailed);
        return 1;
    }
    std::printf(
        "[ui_engine] PASS (%zu quads, %zu clip(s), %zu run(s), %zu frames)\n", peakQuads, peakClips, peakRuns,
        backend.mSubmits
    );
    return 0;
}
