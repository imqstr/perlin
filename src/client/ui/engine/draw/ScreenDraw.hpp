#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/draw/DrawBatch.hpp"
#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::draw {
    struct DrawAnimations {
        std::span<const UiAnimationSlot> mSlots{};
        std::span<const std::uint16_t> mHeads{};
    };
    class DrawOverrides {
    public:
        virtual ~DrawOverrides() = default;
        virtual float alpha(json::ControlIndex) const {
            return 1.f;
        }
        virtual std::optional<std::string_view> label(json::ControlIndex) const {
            return {};
        }
        virtual UiRect placement(json::ControlIndex, const UiRect& rect) const {
            return rect;
        }
        virtual bool image(json::ControlIndex, UiTextureInfo&, UiRect&) const {
            return true;
        }
        virtual void custom(json::ControlIndex, GeometryContext&, const UiRect&) {
        }
    };
    struct DrawStats {
        std::size_t mEmittedControls{};
        std::size_t mRepacks{};
    };
    class ScreenDraw {
    public:
        ScreenDraw(UiServices& services, text::FontSystem& fonts, UiBehaviourSwitches switches = {});
        DrawStats update(
            json::ControlTree& tree, const json::LayoutEngine& layout, const UiFrameInputs& frame, DrawAnimations animations = {},
            DrawOverrides* overrides = nullptr
        );
        [[nodiscard]] std::uint64_t spriteNotification(json::ControlIndex id, std::uint64_t identity) const {
            return this->mBatch.ready() && id < this->mControls.size() && this->mControls[id].mVisible
                           && this->mControls[id].mIdentity == identity
                           && this->mControls[id].mSpriteNotification == this->mFrameSerial
                       ? this->mFrameSerial
                       : 0;
        }
        UiScreenDraw draw() const {
            return this->mBatch.draw();
        }

    private:
        struct SpriteDescription {
            UiTextureHandle mHandle{};
            glm::uvec2 mSize{};
            UiAssetStatus mStatus{};
            bool operator==(const SpriteDescription&) const = default;
        };
        struct Cache {
            std::optional<SpriteDescription> mSpriteDescription{}, mSourceDescription{};
            std::string mSpritePath{};
            std::uint64_t mSpriteNotification{};
            std::uint64_t mIdentity{};
            std::size_t mRetryCapacity{};
            std::int64_t mLayer{};
            float mAlpha{};
            bool mPropagate{};
            bool mVisible{};
            bool mAnimated{};
            std::vector<text::QueuedText> mItems{};
            bool mPending{};
            bool mChanged{};
            std::uint16_t mHead{};
            UiClip mClip{};
            std::optional<UiClip> mImageClip{};
            std::vector<DrawPiece> mPieces{};
            std::vector<PassPoint> mPasses{};
        };
        UiServices& mServices;
        text::FontSystem& mFonts;
        UiBehaviourSwitches mSwitches{};
        DrawBatch mBatch;
        std::vector<Cache> mControls{};
        std::vector<json::ControlIndex> mOrder{};
        std::vector<DrawPiece> mPacked{};
        std::vector<UiClip> mClips{};
        std::vector<PassPoint> mPasses{};
        std::vector<UiAnimationSlot> mSlots{};
        std::uint64_t mGeneration{}, mFrameSerial{};
        std::uint64_t mFontGeneration{};
        float mDelta{};
        std::size_t mCachedCount{};
        double mTime{};
        void emit(
            json::ControlTree& tree, json::ControlIndex id, const json::LayoutEngine& layout, DrawOverrides* overrides,
            bool replay
        );
    };
} // namespace perlin::ui::engine::draw
