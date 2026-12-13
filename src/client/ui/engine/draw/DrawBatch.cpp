#include "client/ui/engine/draw/DrawBatch.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>
namespace perlin::ui::engine::draw {
    DrawBatch::DrawBatch(IUiRenderBackend& backend, UiBehaviourSwitches switches)
        : mBackend(backend), mFeatures(backend.features()), mSwitches(switches) {
    }
    DrawBatch::~DrawBatch() {
        for (auto* buffer : { &this->mGeometry, &this->mClips, &this->mAnimations })
            if (buffer->mCapacity) this->mBackend.destroy(buffer->mId);
    }
    bool DrawBatch::gpuAnimation() const {
        return this->mFeatures.mGpuAnimation && !this->mSwitches.mForceCpuAnimation;
    }
    UiScreenDraw DrawBatch::draw() const {
        if (!this->mReady) return {};
        return { this->mGeometry.mId, this->mClips.mId, this->mAnimations.mId, this->mRuns, this->mPasses };
    }
    void DrawBatch::upload(Buffer& buffer, UiBufferKind kind, std::span<const std::byte> bytes, std::size_t stride) {
        const auto count = bytes.size() / stride;
        const bool exact = kind == UiBufferKind::Animations;
        if (count > buffer.mCapacity || (exact && count != buffer.mCapacity)) {
            const auto capacity = exact ? count : std::max(count, buffer.mCapacity + buffer.mCapacity / 2);
            auto id = capacity ? this->mBackend.createBuffer(kind, static_cast<std::uint32_t>(capacity)) : UiBufferId{};
            if (capacity && id == UiBufferId{}) {
                this->mReady = false;
                return;
            }
            if (buffer.mCapacity) this->mBackend.destroy(buffer.mId);
            buffer.mId = id;
            buffer.mCapacity = capacity;
            buffer.mShadow.clear();
        }
        const auto prior = buffer.mShadow.size() / stride;
        auto differs = [&](std::size_t i) {
            return i >= prior || std::memcmp(buffer.mShadow.data() + i * stride, bytes.data() + i * stride, stride) != 0;
        };
        for (std::size_t i{}; i < count;) {
            if (!differs(i)) {
                ++i;
                continue;
            }
            const auto first = i++;
            while (i < count && differs(i))
                ++i;
            this->mBackend.writeBuffer(
                buffer.mId, static_cast<std::uint32_t>(first), bytes.subspan(first * stride, (i - first) * stride)
            );
        }
        buffer.mShadow.assign(bytes.begin(), bytes.end());
    }
    void DrawBatch::write(
        std::span<const DrawPiece> pieces, std::span<const UiClip> clips, std::span<const UiAnimationSlot> animations,
        std::span<const PassPoint> passes
    ) {
        const bool expanded = !this->mFeatures.mGpuQuadExpansion || this->mSwitches.mForceCpuQuadExpansion;
        this->mReady = true;
        const bool split = !this->mFeatures.mBindlessTextures || this->mSwitches.mForcePageSplit;
        std::vector<UiQuad> quads;
        std::vector<UiVertex> vertices;
        if (expanded)
            vertices.reserve(pieces.size() * 4);
        else
            quads.reserve(pieces.size());
        this->mRuns.clear();
        this->mPasses.clear();
        std::size_t pass{};
        std::uint32_t source{};
        bool boundary = true;
        for (std::uint32_t i{}; i <= pieces.size(); ++i) {
            while (pass < passes.size() && passes[pass].mQuad == i) {
                this->mPasses.push_back({ static_cast<std::uint32_t>(this->mRuns.size()), passes[pass++].mId });
                boundary = true;
            }
            if (i == pieces.size()) break;
            const auto& p = pieces[i];
            const auto bit = p.mQuad.mFlags & BackendTextureBit;
            if (boundary || pieces[i - 1].mLayer != p.mLayer || this->mRuns.back().mMaterial != p.mMaterial
                || (split && (this->mRuns.back().mPage != p.mPage || source != bit))) {
                this->mRuns.push_back({ p.mMaterial, i, 0, p.mPage });
                source = bit;
                boundary = false;
            }
            ++this->mRuns.back().mInstanceCount;
            if (expanded) {
                const auto v = expandUiQuad(p.mQuad);
                vertices.insert(vertices.end(), v.begin(), v.end());
            } else
                quads.push_back(p.mQuad);
        }
        if (expanded)
            this->upload(this->mGeometry, UiBufferKind::Vertices, std::as_bytes(std::span{ vertices }), sizeof(UiVertex));
        else
            this->upload(this->mGeometry, UiBufferKind::Instances, std::as_bytes(std::span{ quads }), sizeof(UiQuad));
        this->tables(clips, animations);
    }
    void DrawBatch::rewrite(std::uint32_t first, std::span<const DrawPiece> pieces) {
        const bool expanded = !this->mFeatures.mGpuQuadExpansion || this->mSwitches.mForceCpuQuadExpansion;
        auto& buffer = this->mGeometry;
        const auto stride = expanded ? sizeof(UiVertex) : sizeof(UiQuad);
        const auto start = static_cast<std::size_t>(first) * (expanded ? 4 : 1);
        std::vector<std::byte> changed;
        std::size_t offset = start;
        auto flush = [&]() {
            if (!changed.empty()) {
                const auto begin = offset - changed.size() / stride;
                this->mBackend.writeBuffer(buffer.mId, static_cast<std::uint32_t>(begin), changed);
                std::memcpy(buffer.mShadow.data() + begin * stride, changed.data(), changed.size());
                changed.clear();
            }
        };
        auto element = [&](std::span<const std::byte> bytes) {
            if (std::memcmp(buffer.mShadow.data() + offset * stride, bytes.data(), stride))
                changed.insert(changed.end(), bytes.begin(), bytes.end());
            else
                flush();
            ++offset;
        };
        for (const auto& p : pieces) {
            if (expanded) {
                for (const auto& v : expandUiQuad(p.mQuad))
                    element(std::as_bytes(std::span(&v, 1)));
            } else
                element(std::as_bytes(std::span(&p.mQuad, 1)));
        }
        flush();
    }
    void DrawBatch::tables(std::span<const UiClip> clips, std::span<const UiAnimationSlot> animations) {
        this->upload(this->mClips, UiBufferKind::Clips, std::as_bytes(clips), sizeof(UiClip));
        this->upload(this->mAnimations, UiBufferKind::Animations, std::as_bytes(animations), sizeof(UiAnimationSlot));
    }
} // namespace perlin::ui::engine::draw
