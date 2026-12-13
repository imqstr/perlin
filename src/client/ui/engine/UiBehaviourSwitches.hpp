#pragma once
#include <array>
#include <cstdint>
namespace perlin::ui::engine {
    enum class QrCorrection : std::uint8_t {
        Low,
        Medium,
        Quartile,
        High
    };
    struct UiBehaviourSwitches {
        bool mDropdownSiblingContent{ true };
        bool mEditLengthInBytes{};
        bool mEditImeOffsetsInBytes{};
        bool mEditExtendedLatin1Only{};
        bool mEditIdentifierPunctuation{};
        bool mEditNumberPunctuation{};
        bool mEditFinishOnBlur{ true };
        bool mEditCaretDevicePixel{};
        std::uint32_t mEditSelectionColor{ 0x806040e0U };
        bool mWidgetSliderStepsAreIntervals{ true };
        bool mWidgetWheelStartsAtTop{ true };
        bool mWidgetTooltipOnHover{ true };
        bool mWidgetScrollTrackPages{ true };
        bool mWidgetRadioWraps{ true };
        bool mWidgetSliderVerticalGrowsUp{ true };
        bool mFocusHighestPrecedence{ true };
        bool mFocusPreferAligned{ true };
        bool mFocusExplicitMayEscape{};
        bool mFocusContainedWrap{};
        bool mFocusRestoreLast{ true };
        bool mGamepadDeflectionAbsolute{ true };
        float mGamepadCursorSpeed{ 320.f };
        float mGamepadCursorDeadzone{ .15f };
        bool mPrimaryPointerUsesMenuSelect{ true };
        float mTouchDragThreshold{ 4.f };
        float mDoublePressSeconds{ .3f };
        bool mControllerScopeRequiresGamepad{};
        float mPointerHeldSeconds{ .3f };
        bool mStopHeldWins{ true };
        float mObfuscationInterval{ .01F };
        bool mLinearBitmapAtOddGuiScale{ true };
        bool mGrayscaleLuminance{ true };
        bool mForcePageSplit{};
        bool mForceCpuAnimation{};
        bool mForceCpuQuadExpansion{};
        bool mMsdfScaleCoverage{ true };
        bool mLaterDefinitionWins{};
        bool mCollectionMembershipPairs{};
        bool mCollectionMembershipNearestFirst{};
        bool mEffectsPixelLayout{};
        bool mLocatorWorldFrustum{ true };
        bool mCompoundTemplateDefaultUsesJson{ true };
        bool mGrayscaleBt601{};
        bool mGrayscaleAfterTint{};
        bool mSpringElasticApproximation{ true };
        bool mUnverifiedInputUsesMenuRouting{};
        bool mCropInSourceTexels{ true };
        bool mPrimarySoundNearestOwner{ true };
        std::array<bool, 4> mSoundOnRelease{ false, true, false, false };
        QrCorrection mQrCorrection{ QrCorrection::Medium };
        std::uint32_t mQrForeground{ 0xff000000u };
        std::uint32_t mQrBackground{ 0xffffffffu };
        unsigned mGifZeroDelayMs{ 10 };
        bool mGradientReverseEndpoints{};
        std::uint32_t mGradientColor1{ 0xffffffffU };
        std::uint32_t mGradientColor2{ 0xff000000U };
        std::uint32_t mSplashColor{ 0xff00ffffU };
        std::array<float, 2> mSplashAnchorOffset{};
        std::array<float, 2> mSplashTwoLineOffset{};
        float mSplashWidthInset{};
        float mSplashSplitWidth{};
        bool mSplashFirstSentenceBreak{};
        std::uint32_t mNameTagForeground{ 0xffffffffU };
        std::uint32_t mNameTagBackground{ 0x80000000U };
        bool mTrialPadsSeconds{ true };
        bool mNamePaddingPerEdge{ true };
        bool mBannerUseFrontUv{ true };
        bool mBannerPreserveAspect{ true };
    };
} // namespace perlin::ui::engine
