#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
namespace perlin::ui::engine::draw {
    struct DrawPiece {
        UiQuad mQuad{};
        UiMaterial mMaterial{};
        std::uint32_t mPage{};
        std::int64_t mLayer{};
    };
    struct PassPoint {
        std::uint32_t mQuad{};
        std::uint32_t mId{};
        bool operator==(const PassPoint&) const = default;
    };
    class DrawBatch {
    public:
        DrawBatch(IUiRenderBackend& backend, UiBehaviourSwitches switches);
        ~DrawBatch();
        DrawBatch(const DrawBatch&) = delete;
        DrawBatch& operator=(const DrawBatch&) = delete;
        void write(
            std::span<const DrawPiece> pieces, std::span<const UiClip> clips, std::span<const UiAnimationSlot> animations,
            std::span<const PassPoint> passes
        );
        void rewrite(std::uint32_t first, std::span<const DrawPiece> pieces);
        void tables(std::span<const UiClip> clips, std::span<const UiAnimationSlot> animations);
        [[nodiscard]] UiScreenDraw draw() const;
        [[nodiscard]] bool ready() const {
            return this->mReady;
        }
        [[nodiscard]] bool gpuAnimation() const;

    private:
        struct Buffer {
            UiBufferId mId{};
            std::size_t mCapacity{};
            std::vector<std::byte> mShadow{};
        };
        IUiRenderBackend& mBackend;
        UiBackendFeatures mFeatures{};
        UiBehaviourSwitches mSwitches{};
        bool mReady{ true };
        Buffer mGeometry{};
        Buffer mClips{};
        Buffer mAnimations{};
        std::vector<UiDrawRun> mRuns{};
        std::vector<UiCustomPass> mPasses{};
        void upload(Buffer& buffer, UiBufferKind kind, std::span<const std::byte> bytes, std::size_t stride);
    };
} // namespace perlin::ui::engine::draw
