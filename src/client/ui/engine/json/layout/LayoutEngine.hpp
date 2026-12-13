#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutAxis.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <vector>
namespace perlin::ui::engine::json {
    struct LayoutResult {
        UiRect mRect{};
        UiRect mClip{};
        UiRect mParentClip{};
        glm::vec2 mScrollExtent{};
        glm::vec2 mScrollOffset{};
        bool mVisible{};
        bool mNaturalUnavailable{};
    };
    struct LayoutStats {
        std::size_t mParsed{};
        std::size_t mMeasured{};
        std::size_t mArranged{};
        std::size_t mMalformedAxes{};
        std::size_t mInvalidPairAxes{};
        std::size_t mDeferredAxes{};
        std::size_t mSingular{};
        bool mLimited{};
    };
    class LayoutEngine {
    public:
        explicit LayoutEngine(ControlTree& tree, UiBehaviourSwitches switches = {});
        LayoutStats layout(const UiFrameInputs& frame);
        [[nodiscard]] const LayoutResult* result(ControlIndex index) const;
        void useResources(IUiAssets& assets, text::FontSystem& fonts);
        void setDisplayText(ControlIndex index, std::optional<std::string> display);
        void setNaturalSize(ControlIndex index, glm::vec2 units);
        [[nodiscard]] std::optional<glm::vec2> animationPair(ControlIndex id, const std::array<LayoutAxis, 2>& pair) const;
        void setAnimatedSize(ControlIndex id, std::optional<glm::vec2> size);
        void setClipRect(ControlIndex index, std::optional<UiRect> local);
        void setScrollOffset(ControlIndex index, glm::vec2 units);
        [[nodiscard]] float guiScale() const {
            return this->mScale;
        }
        [[nodiscard]] UiRect drawRect(const UiRect& units, bool snap) const;

    private:
        using Pair = std::array<LayoutAxis, 2>;
        struct Style {
            Pair mSize{};
            Pair mMin{};
            Pair mMax{};
            Pair mOffset{};
            Pair mClipOffset{};
            Pair mTemplateSize{};
            glm::vec2 mFrom{ .5f };
            glm::vec2 mTo{ .5f };
            glm::ivec2 mGrid{ 1, 1 };
            glm::ivec2 mPosition{ -1, -1 };
            std::int64_t mPriority{};
            std::string mViewport{};
            std::string mContent{};
            std::string mDimensionBinding{};
            int mStack{ -1 };
            int mGrowth{ -1 };
            int mFill{};
            bool mInheritedWidth{};
            bool mInheritedHeight{};
            bool mAnchoredOffset{};
            bool mChildAnchors{};
            bool mUsePriority{};
            bool mIndicator{};
            bool mClipChildren{};
            std::optional<bool> mAllowClip{};
            int mMaximumItems{};
            bool mTemplate{};
            bool mVisible{ true };
        };
        struct Slot {
            std::uint64_t mLifetime{};
            std::uint64_t mBagVersion{};
            std::uint64_t mRoleOwner{};
            DefValue mBoundDimensions{};
            glm::ivec2 mGridDimensions{ 1, 1 };
            std::vector<ControlIndex> mScrollTargets{};
            bool mPortClip{};
            Style mStyle{};
            LayoutResult mResult{};
            glm::vec2 mNatural{};
            std::string mNaturalTexture{};
            std::optional<float> mSpriteAspectSize{};
            int mSpriteAspectAxis{ -1 };
            glm::vec2 mScrollRequest{};
            glm::vec2 mChildSum{};
            glm::vec2 mChildMax{};
            glm::vec2 mAvailable{};
            glm::vec2 mRemaining{};
            glm::vec2 mSiblingMax{};
            glm::vec2 mCell{};
            glm::bvec2 mBlockedParent{};
            glm::bvec2 mBlockedSiblings{};
            glm::bvec2 mBlockedFill{};
            bool mStackVisible{ true };
            glm::bvec2 mUnsolved{};
            glm::vec2 mAnchorFraction{};
            bool mClipped{ true };
            glm::vec2 mSize{};
            std::optional<glm::vec2> mAnimatedSize{};
            std::optional<UiRect> mLocalClip{};
            std::optional<std::string> mDisplayText{};
            UiRect mRaw{};
            UiRect mInputClip{};
            glm::vec2 mInputShift{};
            glm::vec2 mShift{};
            ControlIndex mClipSource{ NoControl };
            ControlIndex mOldPort{ NoControl };
            std::optional<glm::vec2> mNaturalOverride{};
            bool mNeedsNatural{};
            bool mRetryAsset{};
            bool mShown{};
            bool mProjected{};
            bool mInputShown{};
            bool mMeasured{};
            bool mArranged{};
            bool mPending{};
            bool mParsed{};
        };
        struct Item {
            ControlIndex mId{};
            glm::vec2 mSize{};
            bool mShown{};
        };
        ControlTree& mTree;
        IUiAssets* mAssets{};
        text::FontSystem* mFonts{};
        std::uint64_t mFontGeneration{};
        std::vector<Slot> mSlots{};
        LayoutStats mStats{};
        float mScale{ 1.f };
        UiRect mFrame{};
        std::size_t mWork{};
        std::uint64_t mGeneration{};
        bool mStructureValid{ true };
        static constexpr std::size_t MaxLayoutDepth{ 128 };
        bool consume();
        void sync();
        void layoutPass(const UiFrameInputs& frame);
        void natural(ControlIndex id, glm::vec2 available, float wrap = 32767.f);
        void parse(ControlIndex id);
        glm::vec2 measure(ControlIndex id, glm::vec2 available, glm::vec2 remaining, glm::bvec2 blockedParent = {});
        glm::vec2 evaluate(const Pair& pair, ControlIndex id, glm::vec2 available, glm::vec2 remaining, glm::vec2 self) const;
        void arrange(ControlIndex id, UiRect rect, bool shown);
        void arrangeChildren(ControlIndex id);
        void allocateFills(std::vector<Item>& items, glm::vec2 available, int stack, glm::bvec2 blockedParent);
        void inheritSizes(std::vector<Item>& items, glm::vec2 available);
        std::vector<Item> measureChildren(ControlIndex id, glm::vec2 available, glm::bvec2 blockedParent);
        void project(ControlIndex id, glm::vec2 shift, UiRect clip, bool shown, bool allowClip = true);
        void updateScrollParts(ControlIndex id);
        glm::vec2 offset(ControlIndex id, glm::vec2 available, glm::vec2 size) const;
    };
} // namespace perlin::ui::engine::json
