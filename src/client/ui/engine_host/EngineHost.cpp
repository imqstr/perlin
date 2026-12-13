#include "client/ui/engine_host/EngineHost.hpp"

#include "client/systems/gfx/RenderContext.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/util/FnvHash.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <utility>

namespace perlin::ui::engine_host {
    namespace {
        constexpr std::uint32_t ArrayIdBase{ 1U << 24 };
        constexpr std::uint32_t ArrayIdStep{ 1U << 16 };

        // Element stride of each buffer kind. Vertices and instances happen to be
        // the same width today, but they are different records: keep them distinct
        // so a change to either layout cannot silently corrupt the other.
        std::size_t strideOf(engine::UiBufferKind kind) {
            switch (kind) {
            case engine::UiBufferKind::Instances:
                return sizeof(engine::UiQuad);
            case engine::UiBufferKind::Vertices:
                return sizeof(engine::UiVertex);
            case engine::UiBufferKind::Clips:
                return sizeof(engine::UiClip);
            case engine::UiBufferKind::Animations:
                return sizeof(engine::UiAnimationSlot);
            }
            return sizeof(engine::UiQuad);
        }

        struct Resolved {
            std::uint32_t mTexture{};
            std::array<int, 4> mScissor{};
            bool mScissorOn{};
            const engine::UiVertex* mVertices{};
            std::size_t mCount{};
            engine::UiMaterial mMaterial{};
        };
        // Straight RGBA8 to the premultiplied ABGR word Perlin's UI vertices carry.
        std::uint32_t premultiplied(std::uint32_t rgba) {
            const auto a = static_cast<std::uint32_t>((rgba >> 24) & 0xFFU);
            const auto r = ((rgba >> 0) & 0xFFU) * a / 255U;
            const auto g = ((rgba >> 8) & 0xFFU) * a / 255U;
            const auto b = ((rgba >> 16) & 0xFFU) * a / 255U;
            return (a << 24) | (b << 16) | (g << 8) | r;
        }
    } // namespace

    PerlinUiBackend::PerlinUiBackend(RenderContext& renderer) : mRenderer(renderer) {
    }
    PerlinUiBackend::~PerlinUiBackend() {
        this->clearContentPages();
        if (mWhite) this->mRenderer.UiDestroyTexture(mWhite);
        for (auto& [id, array] : this->mArrays) {
            for (const auto texture : array.mTextures)
                if (texture) this->mRenderer.UiDestroyTexture(texture);
        }
        this->mArrays.clear();
    }
    engine::UiBackendFeatures PerlinUiBackend::features() const {
        // Perlin has no shader-side clip or animation tables and no bindless UI
        // texture table, so the engine bakes animation and quad expansion on the
        // CPU and splits runs per page.
        return { .mBindlessTextures = false,
                 .mGpuAnimation = false,
                 .mGpuQuadExpansion = false,
                 .mBoundPageLimit = 1 };
    }
    engine::UiBufferId PerlinUiBackend::createBuffer(engine::UiBufferKind kind, std::uint32_t elementCount) {
        const auto stride = strideOf(kind);
        if (!elementCount || elementCount > (1U << 22)) return {};
        const auto id = mNextBuffer++;
        auto& buffer = this->mBuffers[id];
        buffer.mKind = kind;
        buffer.mStride = stride;
        buffer.mCapacity = elementCount;
        buffer.mBytes.assign(static_cast<std::size_t>(elementCount) * stride, std::byte{});
        return static_cast<engine::UiBufferId>(id);
    }
    void PerlinUiBackend::writeBuffer(
        engine::UiBufferId buffer, std::uint32_t firstElement, std::span<const std::byte> data
    ) {
        const auto it = this->mBuffers.find(static_cast<std::uint32_t>(buffer));
        if (it == this->mBuffers.end() || !it->second.mStride) return;
        auto& info = it->second;
        const auto offset = static_cast<std::size_t>(firstElement) * info.mStride;
        if (offset > info.mBytes.size() || data.size() > info.mBytes.size() - offset) return;
        std::memcpy(info.mBytes.data() + offset, data.data(), data.size());
    }
    engine::UiTextureId PerlinUiBackend::createTextureArray(const engine::UiTextureArrayDesc& desc) {
        if (!desc.mSlices || desc.mSlices > 64 || !desc.mSize.x || !desc.mSize.y) return {};
        const auto index = this->mNextArray++;
        const auto id = ArrayIdBase + index * ArrayIdStep;
        auto& array = this->mArrays[id];
        array.mSize = desc.mSize;
        array.mSlices = desc.mSlices;
        array.mTextures.assign(desc.mSlices, 0);
        return static_cast<engine::UiTextureId>(id);
    }
    void PerlinUiBackend::writeTexture(
        engine::UiTextureId texture, std::uint32_t slice, const engine::UiPixelRect& rect,
        std::span<const std::byte> pixels
    ) {
        const auto base = static_cast<std::uint32_t>(texture);
        const auto it = this->mArrays.find(base);
        if (it == this->mArrays.end() || slice >= it->second.mSlices) return;
        const auto width = rect.mSize.x, height = rect.mSize.y;
        if (!width || !height || rect.mOrigin.x + width > it->second.mSize.x
            || rect.mOrigin.y + height > it->second.mSize.y
            || pixels.size() < static_cast<std::size_t>(width) * height * 4)
            return;
        auto& handle = it->second.mTextures[slice];
        if (!handle) {
            std::vector<std::uint8_t> zero(
                static_cast<std::size_t>(it->second.mSize.x) * it->second.mSize.y * 4, 0
            );
            handle = this->mRenderer.UiCreateTexture(
                static_cast<int>(it->second.mSize.x), static_cast<int>(it->second.mSize.y), zero.data(), false, false
            );
            if (!handle) return;
        }
        this->mRenderer.UiUpdateTexture(
            handle, static_cast<int>(rect.mOrigin.x), static_cast<int>(rect.mOrigin.y), static_cast<int>(width),
            static_cast<int>(height), reinterpret_cast<const std::uint8_t*>(pixels.data()), static_cast<int>(width) * 4
        );
    }
    void PerlinUiBackend::destroy(engine::UiBufferId buffer) {
        this->mBuffers.erase(static_cast<std::uint32_t>(buffer));
    }
    void PerlinUiBackend::destroy(engine::UiTextureId texture) {
        const auto base = static_cast<std::uint32_t>(texture);
        const auto it = this->mArrays.find(base);
        if (it == this->mArrays.end()) return;
        for (const auto handle : it->second.mTextures)
            if (handle) this->mRenderer.UiDestroyTexture(handle);
        this->mArrays.erase(it);
    }
    std::uint16_t PerlinUiBackend::page(std::uint32_t gpuTexture, glm::uvec2 size) {
        if (!gpuTexture) return 0;
        if (const auto it = this->mPageByTexture.find(gpuTexture); it != this->mPageByTexture.end())
            return it->second;
        if (this->mNextPage == 0) return 0;
        const auto page = this->mNextPage++;
        this->mPages[page] = { gpuTexture, size };
        this->mPageByTexture[gpuTexture] = page;
        return page;
    }
    std::uint32_t PerlinUiBackend::gpuTexture(std::uint16_t page) const {
        const auto it = this->mPages.find(page);
        return it == this->mPages.end() ? 0 : it->second.mTexture;
    }
    glm::uvec2 PerlinUiBackend::pageSize(std::uint16_t page) const {
        const auto it = this->mPages.find(page);
        return it == this->mPages.end() ? glm::uvec2{} : it->second.mSize;
    }
    void PerlinUiBackend::clearContentPages() {
        for (const auto& [page, entry] : this->mPages)
            if (entry.mTexture) this->mRenderer.UiDestroyTexture(entry.mTexture);
        this->mPages.clear();
        this->mPageByTexture.clear();
        this->mNextPage = 1;
    }
    std::uint32_t PerlinUiBackend::white() {
        if (mWhite) return mWhite;
        const std::uint8_t texel[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
        mWhite = this->mRenderer.UiCreateTexture(1, 1, texel, true, false);
        return mWhite;
    }
    void PerlinUiBackend::submit(const engine::UiFrameDraw& frame) {
        this->mExtent = frame.mExtent;
        this->mGuiScale = frame.mGuiScale > 0.f ? frame.mGuiScale : 1.f;
        this->mLastRuns = 0;
        if (!frame.mExtent.x || !frame.mExtent.y) return;
        const auto scale = this->mGuiScale;
        const auto extent = frame.mExtent;
        std::vector<Resolved> draws;
        for (const auto& layer : frame.mLayers) {
            if (layer.mKind == engine::UiLayerKind::FlarialSlot) continue;
            const auto& draw = layer.mDraw;
            const auto geometry = this->mBuffers.find(static_cast<std::uint32_t>(draw.mInstances));
            const auto clips = this->mBuffers.find(static_cast<std::uint32_t>(draw.mClips));
            if (geometry == this->mBuffers.end() || !geometry->second.mStride) continue;
            // Only the expanded route is supported: this backend advertises no GPU
            // quad expansion, so the draw builder always writes four vertices per
            // quad. An instance buffer would need a different vertex layout, so it
            // is skipped rather than misread.
            if (geometry->second.mKind != engine::UiBufferKind::Vertices) continue;
            const auto vertexCount = geometry->second.mBytes.size() / sizeof(engine::UiVertex);
            const auto* vertices = reinterpret_cast<const engine::UiVertex*>(geometry->second.mBytes.data());
            const engine::UiClip* clipTable{};
            std::size_t clipCount{};
            if (clips != this->mBuffers.end()) {
                clipTable = reinterpret_cast<const engine::UiClip*>(clips->second.mBytes.data());
                clipCount = clips->second.mBytes.size() / sizeof(engine::UiClip);
            }
            for (const auto& run : layer.mDraw.mRuns) {
                const auto first = static_cast<std::size_t>(run.mFirstInstance) * 4;
                const auto count = static_cast<std::size_t>(run.mInstanceCount) * 4;
                if (!count || first + count > vertexCount) continue;
                Resolved entry;
                entry.mScissor = { 0, 0, static_cast<int>(extent.x), static_cast<int>(extent.y) };
                entry.mMaterial = run.mMaterial;
                entry.mVertices = vertices + first;
                entry.mCount = count;
                const auto& head = vertices[first];
                const bool solid = (head.mFlags & engine::SampleMask) == static_cast<std::uint32_t>(engine::UiSample::Solid);
                if (solid) {
                    // A solid carries colour in the vertex tint and nothing to
                    // sample; a two-stop gradient has already been baked into the
                    // corner colours by the engine's CPU expansion, so the same
                    // white texel reproduces it exactly.
                    entry.mTexture = this->white();
                    if (!entry.mTexture) continue;
                } else if ((head.mFlags & engine::BackendTextureBit) != 0) {
                    const auto base = static_cast<std::uint32_t>(run.mPage);
                    const auto array = this->mArrays.find(base);
                    if (array == this->mArrays.end()) continue;
                    const auto slice = static_cast<std::uint32_t>(head.mTexture) - base;
                    if (slice >= array->second.mTextures.size()) continue;
                    entry.mTexture = array->second.mTextures[slice];
                    // A slice that has not been written yet has no GPU storage.
                    if (!entry.mTexture) continue;
                } else {
                    const auto page = static_cast<std::uint16_t>(run.mPage);
                    const auto found = this->mPages.find(page);
                    if (found == this->mPages.end()) continue;
                    entry.mTexture = found->second.mTexture;
                    if (!entry.mTexture) continue;
                }
                const auto clipIndex = static_cast<std::size_t>(head.mClip);
                if (clipIndex && clipIndex <= clipCount) {
                    const auto& bounds = clipTable[clipIndex - 1].mBounds;
                    const auto x0 = static_cast<int>(std::floor(bounds.x * scale));
                    const auto y0 = static_cast<int>(std::floor(bounds.y * scale));
                    const auto x1 = static_cast<int>(std::ceil(bounds.z * scale));
                    const auto y1 = static_cast<int>(std::ceil(bounds.w * scale));
                    entry.mScissor = { std::max(0, x0), std::max(0, y0),
                                       std::min(static_cast<int>(extent.x), x1),
                                       std::min(static_cast<int>(extent.y), y1) };
                    entry.mScissorOn = true;
                }
                draws.push_back(entry);
            }
        }
        // Emit one frame mesh per run. Consecutive runs that share a texture and
        // scissor are merged so the renderer sees as few draws as possible.
        std::size_t begin{};
        while (begin < draws.size()) {
            std::size_t end = begin + 1;
            while (end < draws.size() && draws[end].mTexture == draws[begin].mTexture
                   && draws[end].mScissor == draws[begin].mScissor && draws[end].mMaterial == draws[begin].mMaterial
                   && draws[end].mCount == 4 && draws[begin].mCount == 4 && draws[end].mVertices
                          == draws[begin].mVertices + 4 * (end - begin))
                ++end;
            std::vector<UiVertex> vertices;
            vertices.reserve((end - begin) * 4);
            for (auto i = begin; i < end; ++i)
                for (std::size_t v = 0; v < draws[i].mCount; ++v) {
                    const auto& source = draws[i].mVertices[v];
                    vertices.push_back(
                        { source.mPosition.x, source.mPosition.y, 0.F, premultiplied(source.mColor), source.mUv.x,
                          source.mUv.y }
                    );
                }
            if (!vertices.empty() && vertices.size() % 4 == 0) {
                const auto mesh = this->mRenderer.UiCreateFrameQuadMesh(
                    vertices.data(), static_cast<std::uint32_t>(vertices.size())
                );
                if (mesh) {
                    UiDraw command;
                    command.mesh = mesh;
                    command.texture = draws[begin].mTexture;
                    command.model[0] = scale;
                    command.model[5] = scale;
                    command.model[10] = 1.F;
                    command.premultiplied = true;
                    if (draws[begin].mMaterial == engine::UiMaterial::InvertBlend) {
                        command.customBlend = true;
                        command.blendSrc = BlendFactor::InvDstColor;
                        command.blendDst = BlendFactor::InvSrcColor;
                    }
                    if (draws[begin].mScissorOn) {
                        command.scissor = true;
                        command.scissorRect[0] = draws[begin].mScissor[0];
                        command.scissorRect[1] = draws[begin].mScissor[1];
                        command.scissorRect[2] =
                            std::max(0, draws[begin].mScissor[2] - draws[begin].mScissor[0]);
                        command.scissorRect[3] =
                            std::max(0, draws[begin].mScissor[3] - draws[begin].mScissor[1]);
                    }
                    this->mRenderer.UiSubmit(UiLayer::Gui, command);
                    this->mRenderer.UiDestroyMesh(mesh);
                    ++this->mLastRuns;
                }
            }
            begin = end;
        }
    }

    // ------------------------------------------------------------------ jobs

    engine::UiJobHandle InlineJobs::submit(engine::UniqueFunction<void()> work) {
        auto job = std::make_shared<Job>();
        job->mWork = std::move(work);
        this->mJobs.push_back(std::move(job));
        return static_cast<engine::UiJobHandle>(this->mBase + this->mJobs.size());
    }
    bool InlineJobs::done(engine::UiJobHandle job) const {
        const auto handle = static_cast<std::uint64_t>(job);
        if (handle <= this->mBase) return true; // already retired: it finished
        const auto index = static_cast<std::size_t>(handle - this->mBase - 1);
        return index >= this->mJobs.size() || this->mJobs[index]->mDone;
    }
    void InlineJobs::drain() {
        // Run queued work in submission order; a job may enqueue more work, so the
        // bound is re-read every iteration.
        for (std::size_t i{}; i < this->mJobs.size(); ++i) {
            auto job = this->mJobs[i];
            if (job->mDone || !job->mWork) continue;
            job->mWork();
            job->mDone = true;
            job->mWork = nullptr;
        }
        // Retire finished work from the front so handles stay valid.
        while (!this->mJobs.empty() && this->mJobs.front()->mDone) {
            this->mJobs.pop_front();
            ++this->mBase;
        }
    }

    // ----------------------------------------------------------------- events

    bool EngineEventSink::wants(engine::UiEventKind kind) const {
        switch (kind) {
        case engine::UiEventKind::ScreenDrawn:
            return static_cast<bool>(mScreenDrawn);
        case engine::UiEventKind::ControlTree:
            return static_cast<bool>(mControlTree);
        case engine::UiEventKind::RewriteText:
            return static_cast<bool>(mRewriteText);
        case engine::UiEventKind::TextPlacement:
            return static_cast<bool>(mTextPlacement);
        case engine::UiEventKind::HotbarSelected:
            return static_cast<bool>(mHotbarSelected);
        case engine::UiEventKind::Crosshair:
            return static_cast<bool>(mCrosshair);
        case engine::UiEventKind::HoverBox:
            return static_cast<bool>(mHoverBox);
        case engine::UiEventKind::MobEffects:
            return static_cast<bool>(mMobEffects);
        case engine::UiEventKind::FlyingItems:
            return static_cast<bool>(mFlyingItems);
        case engine::UiEventKind::Coordinates:
            return static_cast<bool>(mCoordinates);
        case engine::UiEventKind::DisplayCoordinates:
            return static_cast<bool>(mDisplayCoordinates);
        }
        return false;
    }
    void EngineEventSink::screenDrawn(const engine::ScreenInfo& screen, engine::DrawContext& draw) {
        if (mScreenDrawn) mScreenDrawn(screen, draw);
    }
    void EngineEventSink::controlTree(
        const engine::ScreenInfo& screen, const engine::ControlTreeView& tree, engine::DrawContext& draw
    ) {
        if (mControlTree) mControlTree(screen, tree, draw);
    }
    void EngineEventSink::rewriteText(
        const engine::ScreenInfo& screen, std::string_view control, std::string& text
    ) {
        if (mRewriteText) mRewriteText(screen, control, text);
    }
    void EngineEventSink::textPlacement(
        const engine::ScreenInfo& screen, std::string_view control, engine::UiRect& rect
    ) {
        if (mTextPlacement) mTextPlacement(screen, control, rect);
    }
    void EngineEventSink::hotbarSelected(
        engine::DrawContext& draw, engine::UiTextureHandle& texture, engine::UiRect& rect, bool& cancel
    ) {
        if (mHotbarSelected) mHotbarSelected(draw, texture, rect, cancel);
    }
    void EngineEventSink::crosshair(engine::DrawContext& draw, const engine::UiRect& rect, bool& cancel) {
        if (mCrosshair) mCrosshair(draw, rect, cancel);
    }
    void EngineEventSink::hoverBox(
        engine::DrawContext& draw, const engine::UiRect& rect, std::string_view text, bool& cancel
    ) {
        if (mHoverBox) mHoverBox(draw, rect, text, cancel);
    }
    void EngineEventSink::mobEffects(
        engine::DrawContext& draw, const engine::UiRect& rect, std::span<const engine::HudEffect> effects,
        bool& cancel
    ) {
        if (mMobEffects) mMobEffects(draw, rect, effects, cancel);
    }
    void EngineEventSink::flyingItems(
        engine::DrawContext& draw, std::span<const engine::FlyingItem> items, bool& cancel
    ) {
        if (mFlyingItems) mFlyingItems(draw, items, cancel);
    }
    void EngineEventSink::coordinates(glm::ivec3& position) {
        if (mCoordinates) mCoordinates(position);
    }
    void EngineEventSink::displayCoordinates(bool& display) {
        if (mDisplayCoordinates) mDisplayCoordinates(display);
    }

    // --------------------------------------------------------------- previews

    engine::PreviewTicket EnginePreviewService::request(const engine::PreviewRequest& request) {
        const auto ticket = static_cast<engine::PreviewTicket>(++mNextTicket);
        Ticket entry;
        entry.mRequest = request;
        if (mResolve) entry.mResult = mResolve(request);
        this->mTickets[static_cast<std::uint64_t>(ticket)] = std::move(entry);
        return ticket;
    }
    std::optional<engine::UiTextureHandle> EnginePreviewService::poll(engine::PreviewTicket ticket) {
        const auto it = this->mTickets.find(static_cast<std::uint64_t>(ticket));
        return it == this->mTickets.end() ? std::nullopt : it->second.mResult;
    }
    void EnginePreviewService::release(engine::PreviewTicket ticket) {
        this->mTickets.erase(static_cast<std::uint64_t>(ticket));
    }

    // ------------------------------------------------------------------ icons

    std::optional<engine::ItemIcon> EngineItemIcons::icon(const engine::ItemIconKey& key) {
        engine::ItemIcon out;
        if (!mLookup || !mLookup(key, out)) return std::nullopt;
        return out;
    }

    // ---------------------------------------------------------------- control

    EngineScreenLogic::EngineScreenLogic(std::shared_ptr<EngineData> data, std::string name)
        : mData(std::move(data)), mName(std::move(name)) {
    }
    bool EngineScreenLogic::alive() const {
        return mData && mData->alive();
    }
    void EngineScreenLogic::tick() {
        if (mData) mData->tick();
    }
    void EngineScreenLogic::readBinding(const engine::json::BindingKey& key, engine::json::PropertyBag& out) {
        if (!mData) return;
        const auto name = mData->mNames.find(key.mNameHash);
        if (name.empty()) return;
        if (key.mType == engine::json::BindingType::Collection && key.mCollectionIndex >= 0) {
            engine::UiValue value;
            if (mData->collectionValue(key.mCollectionName, key.mCollectionIndex, name, value))
                out.mValues[key.mNameHash] = std::move(value);
            return;
        }
        if (key.mType == engine::json::BindingType::CollectionDetails) return;
        // A collection length is authored as an ordinary global whose binding
        // record names the collection. The name alone is ambiguous, so it is
        // answered from the provider's row count before any global lookup.
        if (!key.mCollectionName.empty() && name.ends_with("collection_length")) {
            out.mValues[key.mNameHash] = static_cast<std::int64_t>(mData->collectionSize(key.mCollectionName));
            return;
        }
        engine::UiValue value;
        if (mData->global(name, value)) out.mValues[key.mNameHash] = std::move(value);
    }
    engine::json::ViewRequestBits EngineScreenLogic::sendEvent(const engine::json::ScreenEventData& event) {
        return mData ? mData->event(event) : 0;
    }
    void EngineScreenLogic::setViewCommands(engine::json::ViewCommands& commands) {
        mCommands = &commands;
        if (mData) mData->commands(commands);
    }
    void EngineScreenLogic::screenVariables(engine::UiVariableScope& out) const {
        if (mData) mData->screenVariables(out);
    }
} // namespace perlin::ui::engine_host
