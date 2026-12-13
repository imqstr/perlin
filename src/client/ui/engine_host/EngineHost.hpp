#pragma once
// Host bridge between Perlin and the JSON UI engine.
//
// The engine (src/client/ui/engine) owns JSON parsing, control construction,
// layout, animation, input routing and text. This header declares the Perlin
// side of that contract: pack content ingestion, the render backend that maps
// engine draw records onto RenderContext, the host services the engine asks
// for, and a controller adapter that answers bindings from a data provider.

#include "client/ui/engine/UiEvents.hpp"
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiSystem.hpp"
#include "client/ui/engine/UiTextEnvironment.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine_host/NameTable.hpp"
#include "util/JsonValue.hpp"

#include <atomic>
#include <deque>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin {
    class RenderContext;
    class TexturePack;
    struct Texture;
} // namespace perlin

namespace perlin::ui {
    class UiAssets;
} // namespace perlin::ui

namespace perlin::ui::engine_host {

    // ---------------------------------------------------------------- backend

    // GPU storage for textures the engine asks for by page address. The engine
    // addresses content textures as page|slice<<16 and engine-created texture
    // arrays as base+slice; this backend resolves both to Perlin texture handles.
    class PerlinUiBackend final : public engine::IUiRenderBackend {
    public:
        explicit PerlinUiBackend(RenderContext& renderer);
        ~PerlinUiBackend() override;

        [[nodiscard]] engine::UiBackendFeatures features() const override;
        [[nodiscard]] engine::UiBufferId createBuffer(engine::UiBufferKind kind, std::uint32_t elementCount) override;
        void writeBuffer(
            engine::UiBufferId buffer, std::uint32_t firstElement, std::span<const std::byte> data
        ) override;
        [[nodiscard]] engine::UiTextureId
        createTextureArray(const engine::UiTextureArrayDesc& desc) override;
        void writeTexture(
            engine::UiTextureId texture, std::uint32_t slice, const engine::UiPixelRect& rect,
            std::span<const std::byte> pixels
        ) override;
        void destroy(engine::UiBufferId buffer) override;
        void destroy(engine::UiTextureId texture) override;
        void submit(const engine::UiFrameDraw& frame) override;

        // Content texture registry used by the asset adapter.
        [[nodiscard]] std::uint16_t page(std::uint32_t gpuTexture, glm::uvec2 size);
        [[nodiscard]] std::uint32_t gpuTexture(std::uint16_t page) const;
        [[nodiscard]] glm::uvec2 pageSize(std::uint16_t page) const;
        void clearContentPages();

        // Frame extent and GUI scale of the most recent submit, in physical
        // pixels and physical pixels per GUI unit.
        [[nodiscard]] glm::uvec2 extent() const {
            return mExtent;
        }
        [[nodiscard]] float guiScale() const {
            return mGuiScale;
        }
        // Number of draw runs submitted in the last frame, for diagnostics.
        [[nodiscard]] std::size_t lastRunCount() const {
            return mLastRuns;
        }

    private:
        struct Buffer {
            engine::UiBufferKind mKind{};
            std::size_t mStride{};
            std::size_t mCapacity{};
            std::vector<std::byte> mBytes{};
        };
        struct Array {
            glm::uvec2 mSize{};
            std::uint32_t mSlices{};
            std::vector<std::uint32_t> mTextures{}; // lazily created, one per slice
        };
        struct Page {
            std::uint32_t mTexture{};
            glm::uvec2 mSize{};
        };
        RenderContext& mRenderer;
        std::uint32_t mNextBuffer{ 1 };
        std::uint32_t mNextArray{ 1 };
        std::uint16_t mNextPage{ 1 };
        // One-texel white texture used for solid fills and gradients, which carry
        // colour only and must not sample the page table.
        std::uint32_t mWhite{};
        [[nodiscard]] std::uint32_t white();
        std::unordered_map<std::uint32_t, Buffer> mBuffers{};
        std::unordered_map<std::uint32_t, Array> mArrays{};
        std::unordered_map<std::uint16_t, Page> mPages{};
        std::unordered_map<std::uint32_t, std::uint16_t> mPageByTexture{};
        glm::uvec2 mExtent{};
        float mGuiScale{ 1.f };
        std::size_t mLastRuns{};
    };

    // Resolves pack-relative texture paths the way authored JSON expects, decodes
    // them through the platform image loader, uploads premultiplied RGBA and
    // returns the engine's page/slice address plus nine-slice metadata.
    class EngineAssets final : public engine::IUiAssets {
    public:
        // `images` is the client's image store; injecting it keeps this adapter free
        // of hidden globals and lets a test substitute its own.
        EngineAssets(RenderContext& renderer, PerlinUiBackend& backend, ::perlin::ui::UiAssets& images);
        ~EngineAssets() override;
        [[nodiscard]] engine::UiTextureInfo texture(std::string_view path) override;
        [[nodiscard]] std::optional<engine::content::TextureRef>
        fontPage(const engine::content::FontPageKey& key) override;
        void invalidate();
        // Registers a decoded image (font sheets) under a pack-relative path.
        [[nodiscard]] engine::content::TextureRef
        registerImage(std::string_view path, const ::perlin::Texture& image);

    private:
        RenderContext& mRenderer;
        PerlinUiBackend& mBackend;
        ::perlin::ui::UiAssets& mImages;
        std::unordered_map<std::string, engine::UiTextureInfo> mDecoded{};
        std::unordered_map<std::string, engine::content::TextureRef> mPages{};
        std::uint32_t mGeneration{};
    };

    // The default asset service: pack-relative image lookup through the client's
    // image store, premultiplied uploads and nine-slice metadata. Targets that
    // link the engine without the client supply their own definition.
    [[nodiscard]] std::unique_ptr<engine::IUiAssets>
    createPerlinAssets(RenderContext& renderer, PerlinUiBackend& backend);

    // ---------------------------------------------------------------- services

    // Jobs run on the calling thread. The engine tolerates late completion, and
    // UI work is bounded, so a queue keeps glyph and document work predictable
    // without a second thread pool.
    class InlineJobs final : public engine::IUiJobs {
    public:
        [[nodiscard]] engine::UiJobHandle submit(engine::UniqueFunction<void()> work) override;
        [[nodiscard]] bool done(engine::UiJobHandle job) const override;
        // Runs queued work; call once per frame before UiSystem::update.
        void drain();

    private:
        struct Job {
            engine::UniqueFunction<void()> mWork{};
            bool mDone{};
        };
        // Completed jobs are retired from the front only, so a handle the engine
        // still holds always addresses the job it was issued for. `mBase` is the
        // number of entries already retired.
        std::deque<std::shared_ptr<Job>> mJobs{};
        std::uint64_t mBase{};
    };

    class EngineSoundSink final : public engine::IUiSoundSink {
    public:
        using Play = std::function<void(std::string_view name, float volume, float pitch)>;
        void play(std::string_view name, float volume, float pitch) override {
            if (mPlay) mPlay(name, volume, pitch);
        }
        Play mPlay{};
    };

    // Forwards engine callbacks to Perlin. Every hook is optional; an unset hook
    // reports no interest so the engine keeps its built-in behaviour.
    class EngineEventSink final : public engine::IUiEventSink {
    public:
        [[nodiscard]] bool wants(engine::UiEventKind kind) const override;
        void screenDrawn(const engine::ScreenInfo& screen, engine::DrawContext& draw) override;
        void controlTree(
            const engine::ScreenInfo& screen, const engine::ControlTreeView& tree, engine::DrawContext& draw
        ) override;
        void rewriteText(const engine::ScreenInfo& screen, std::string_view control, std::string& text) override;
        void textPlacement(const engine::ScreenInfo& screen, std::string_view control, engine::UiRect& rect) override;
        void hotbarSelected(
            engine::DrawContext& draw, engine::UiTextureHandle& texture, engine::UiRect& rect, bool& cancel
        ) override;
        void crosshair(engine::DrawContext& draw, const engine::UiRect& rect, bool& cancel) override;
        void hoverBox(
            engine::DrawContext& draw, const engine::UiRect& rect, std::string_view text, bool& cancel
        ) override;
        void mobEffects(
            engine::DrawContext& draw, const engine::UiRect& rect, std::span<const engine::HudEffect> effects,
            bool& cancel
        ) override;
        void flyingItems(
            engine::DrawContext& draw, std::span<const engine::FlyingItem> items, bool& cancel
        ) override;
        void coordinates(glm::ivec3& position) override;
        void displayCoordinates(bool& display) override;

        std::function<void(const engine::ScreenInfo&, engine::DrawContext&)> mScreenDrawn{};
        std::function<void(const engine::ScreenInfo&, const engine::ControlTreeView&, engine::DrawContext&)>
            mControlTree{};
        std::function<void(const engine::ScreenInfo&, std::string_view, std::string&)> mRewriteText{};
        std::function<void(const engine::ScreenInfo&, std::string_view, engine::UiRect&)> mTextPlacement{};
        std::function<void(engine::DrawContext&, engine::UiTextureHandle&, engine::UiRect&, bool&)> mHotbarSelected{};
        std::function<void(engine::DrawContext&, const engine::UiRect&, bool&)> mCrosshair{};
        std::function<void(engine::DrawContext&, const engine::UiRect&, std::string_view, bool&)> mHoverBox{};
        std::function<void(engine::DrawContext&, const engine::UiRect&, std::span<const engine::HudEffect>, bool&)>
            mMobEffects{};
        std::function<void(engine::DrawContext&, std::span<const engine::FlyingItem>, bool&)> mFlyingItems{};
        std::function<void(glm::ivec3&)> mCoordinates{};
        std::function<void(bool&)> mDisplayCoordinates{};
    };

    // Perlin draws model previews with its own entity renderer outside the UI
    // pass, so this service only reports tickets the host already produced.
    class EnginePreviewService final : public engine::IPreviewRenderService {
    public:
        using Resolve = std::function<std::optional<engine::UiTextureHandle>(const engine::PreviewRequest&)>;
        // Names the cached image a preview request refers to. The client owns how
        // models are rendered, so it decides the key; the engine only carries an
        // opaque subject. Model kinds without a key are answered from the doll key
        // the driver publishes each frame.
        using ResolveKey = std::function<std::string(const engine::PreviewRequest&)>;
        [[nodiscard]] std::string resolveKey(const engine::PreviewRequest& request) const {
            if (mResolveKey)
                return mResolveKey(request);
            switch (request.mKind) {
                case engine::PreviewKind::PaperDoll:
                case engine::PreviewKind::Player:
                    return mDollKey;
                default:
                    return {};
            }
        }
        // The head-cache entry holding the local player rendered as a paper doll.
        // Re-published by the driver whenever the skin or the doll's facing changes.
        void setDollKey(std::string key) {
            mDollKey = std::move(key);
        }
        [[nodiscard]] const std::string& dollKey() const {
            return mDollKey;
        }
        [[nodiscard]] engine::PreviewTicket request(const engine::PreviewRequest& request) override;
        [[nodiscard]] std::optional<engine::UiTextureHandle> poll(engine::PreviewTicket ticket) override;
        void release(engine::PreviewTicket ticket) override;
        Resolve mResolve{};
        ResolveKey mResolveKey{};
        std::string mDollKey{};

    private:
        struct Ticket {
            engine::PreviewRequest mRequest{};
            std::optional<engine::UiTextureHandle> mResult{};
        };
        std::unordered_map<std::uint64_t, Ticket> mTickets{};
        std::uint64_t mNextTicket{};
    };

    using ItemIconLookup = std::function<bool(const engine::ItemIconKey&, engine::ItemIcon&)>;
    class EngineItemIcons final : public engine::IItemIconService {
    public:
        [[nodiscard]] std::optional<engine::ItemIcon> icon(const engine::ItemIconKey& key) override;
        ItemIconLookup mLookup{};
    };

    // ---------------------------------------------------------------- content

    // One resource pack layer, highest priority last, expressed the way the
    // engine's content readers expect: relative path plus borrowed bytes.
    struct PackLayer {
        std::string mName{};
        std::vector<std::pair<std::string, std::vector<std::byte>>> mFiles{};
    };

    // Reads ui/**.json, font/** and texts/*.lang from a resource directory. Used
    // for the extracted vanilla root and the per-player UI override folders that
    // Perlin keeps outside the pack stack.
    PackLayer readDirectoryLayer(const std::string& directory, std::string name);

    struct EngineContent {
        std::shared_ptr<const engine::content::UiDocumentSet> mDocuments{};
        std::shared_ptr<const engine::content::FontData> mFonts{};
        std::shared_ptr<const engine::content::StringTable> mStrings{};
        std::uint32_t mGeneration{};
        std::vector<std::string> mDiagnostics{};
        std::vector<std::string> mPagePaths{};
    };

    using ImageDecode = std::function<bool(std::string_view path, ::perlin::Texture& out)>;

    // Reads every `ui/**.json`, `font/**` and `texts/*.lang` entry from the packs
    // in priority order and builds the immutable content snapshot the engine
    // publishes at a frame boundary. Bitmap pages are decoded through the supplied
    // platform hook because image decoding belongs to Perlin, not the engine.
    EngineContent buildEngineContent(
        std::span<const PackLayer> packsLowestFirst, std::uint32_t generation, const ImageDecode& decode
    );

    // Gathers the UI, font and language files of the mounted resource packs,
    // ordered lowest priority first as the content readers expect.
    std::vector<PackLayer> collectPackLayers(::perlin::TexturePack& packs);

    // ---------------------------------------------------------------- controls

    struct FactoryRow {
        std::string mId{};
        engine::UiVariableScope mVars{};
        std::string mCollection{};
        int mIndex{ -1 };
        std::string mIdentity{};
        double mAge{};
    };

    // Data provider behind a JSON screen. The engine asks for globals,
    // collection rows and factory rows by name and never sees Perlin types.
    class EngineData {
    public:
        virtual ~EngineData() = default;
        [[nodiscard]] virtual bool global(std::string_view name, engine::UiValue& out) const = 0;
        [[nodiscard]] virtual int collectionSize(std::string_view collection) const {
            return 0;
        }
        [[nodiscard]] virtual bool collectionValue(
            std::string_view collection, int index, std::string_view binding, engine::UiValue& out
        ) const {
            return false;
        }
        [[nodiscard]] virtual std::vector<FactoryRow> factory(std::string_view name) const {
            return {};
        }
        virtual void screenVariables(engine::UiVariableScope& out) const {
        }
        // Called each frame before bindings update.
        virtual void tick() {
        }
        // Screen events (buttons, edits, sliders, animations, custom).
        virtual engine::json::ViewRequestBits event(const engine::json::ScreenEventData&) {
            return 0;
        }
        // Filled once after construction so the controller can honour commands.
        virtual void commands(engine::json::ViewCommands&) {
        }
        // False when the game object owning this screen disappeared.
        [[nodiscard]] virtual bool alive() const {
            return true;
        }
        // Bindings the provider answers, so their hashes can be resolved back to
        // names. Populated by the provider itself.
        NameTable mNames{};
    };

    // IScreenLogic over an EngineData provider. Resolves binding hashes through
    // the provider's name table and routes events back to it.
    class EngineScreenLogic final : public engine::json::IScreenLogic {
    public:
        explicit EngineScreenLogic(std::shared_ptr<EngineData> data, std::string name);
        [[nodiscard]] bool alive() const override;
        void tick() override;
        void readBinding(const engine::json::BindingKey& key, engine::json::PropertyBag& out) override;
        engine::json::ViewRequestBits sendEvent(const engine::json::ScreenEventData& event) override;
        void setViewCommands(engine::json::ViewCommands& commands) override;
        void screenVariables(engine::UiVariableScope& out) const override;
        [[nodiscard]] const std::string& name() const {
            return mName;
        }
        [[nodiscard]] const std::shared_ptr<EngineData>& data() const {
            return mData;
        }

    private:
        std::shared_ptr<EngineData> mData;
        std::string mName;
        engine::json::ViewCommands* mCommands{};
    };

    // ---------------------------------------------------------------- runtime

    // Wires the item-icon and preview services to the client: icons resolve through
    // the item renderer, and model previews (paper doll, inventory player, horse)
    // through the skin-head cache the client pre-renders into. Declared here so a
    // driver installs them without knowing how either is produced.
    void bindPerlinItemIcons(EngineItemIcons& icons, ::perlin::ui::UiAssets& images, EngineAssets& assets);
    void bindPerlinPreviews(EnginePreviewService& previews, ::perlin::ui::UiAssets& images, EngineAssets& assets);

    // Owns the engine, its services and the published content for one viewport.
    // One instance drives one independently sized UI surface; Perlin uses one for
    // the screen stack and one for the HUD.
    class EngineRuntime {
    public:
        struct Config {
            engine::UiBehaviourSwitches mSwitches{};
            engine::UiGlobalVariables mGlobals{};
        };
        // The asset service is supplied by the caller and must outlive the runtime.
        // Keeping it a reference means this translation unit never names the Perlin
        // implementation, so a test or tool can link the runtime alone.
        EngineRuntime(RenderContext& renderer, engine::IUiAssets& assets, Config config);
        ~EngineRuntime();
        EngineRuntime(const EngineRuntime&) = delete;
        EngineRuntime& operator=(const EngineRuntime&) = delete;

        // Publishes new content at the next frame boundary.
        void setContent(EngineContent content);
        [[nodiscard]] bool hasContent() const {
            return mHasContent;
        }
        [[nodiscard]] std::uint32_t contentGeneration() const {
            return mGeneration;
        }

        [[nodiscard]] engine::UiScreenId push(std::string_view name, std::shared_ptr<EngineData> data);
        void pop(engine::UiScreenId screen);
        void input(std::span<const engine::UiInputEvent> events);
        void update(const engine::UiFrameInputs& frame);

        // Publishes the immutable globals snapshot. Values rarely change; the
        // engine rebuilds trees only when the snapshot differs.
        void setGlobals(std::shared_ptr<const engine::UiGlobalVariables> globals);
        void setTextEnvironment(std::shared_ptr<const engine::UiTextEnvironment> text);
        [[nodiscard]] std::shared_ptr<const engine::UiGlobalVariables> globals() const {
            return mGlobals;
        }

        [[nodiscard]] PerlinUiBackend& backend() {
            return mBackend;
        }
        [[nodiscard]] engine::IUiAssets& assets() {
            return mAssets;
        }
        [[nodiscard]] InlineJobs& jobs() {
            return mJobs;
        }
        [[nodiscard]] EngineEventSink& events() {
            return mEvents;
        }
        [[nodiscard]] EngineSoundSink& sounds() {
            return mSounds;
        }
        [[nodiscard]] EnginePreviewService& previews() {
            return mPreviews;
        }
        [[nodiscard]] EngineItemIcons& icons() {
            return mIcons;
        }
        [[nodiscard]] engine::UiSystem& system() {
            return *mSystem;
        }
        [[nodiscard]] const engine::UiBehaviourSwitches& switches() const {
            return mSwitches;
        }
        [[nodiscard]] std::size_t lastRunCount() const {
            return mBackend.lastRunCount();
        }

    private:
        engine::UiBehaviourSwitches mSwitches{};
        PerlinUiBackend mBackend;
        InlineJobs mJobs{};
        EngineSoundSink mSounds{};
        EngineEventSink mEvents{};
        EnginePreviewService mPreviews{};
        EngineItemIcons mIcons{};
        engine::IUiAssets& mAssets;
        std::optional<engine::UiServices> mServices{};
        std::unique_ptr<engine::UiSystem> mSystem{};
        std::shared_ptr<const engine::UiGlobalVariables> mGlobals{};
        bool mHasContent{};
        std::uint32_t mGeneration{};
    };

} // namespace perlin::ui::engine_host
