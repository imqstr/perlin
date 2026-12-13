#pragma once
#include "client/ui/engine/content/TextureRef.hpp"
#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace perlin::ui::engine {
    enum class HudGameMode : std::uint8_t {
        Survival,
        Creative,
        Adventure,
        Default,
        Spectator
    };
    enum class HudPointer : std::uint8_t {
        Mouse,
        Gamepad,
        Touch,
        Directional
    };
    enum class HudAimItem : std::uint8_t {
        Other,
        Bow,
        Trident,
        Crossbow,
        Spyglass
    };
    struct HudVehicle {
        float mHealth{};
        float mLastHealth{};
        float mMaxHealth{};
        int mHurtTicks{};
        bool mMob{};
        bool mRegeneration{};
        bool mSupportsJump{};
        bool mCanDash{};
        bool mDashCooldown{};
    };
    struct HudWaypointBand {
        double mMinDistance{};
        double mMaxDistance{ std::numeric_limits<double>::infinity() };
        std::string mTexture{};
        glm::vec2 mScale{ 1.f };
    };
    struct HudWaypoint {
        std::uint64_t mId{};
        glm::dvec3 mPosition{};
        std::uint32_t mColor{ 0xffffffffu };
        bool mActive{ true };
        std::optional<content::TextureRef> mPortrait{};
        std::string mStyleTexture{};
        std::optional<glm::vec2> mStyleScale{};
        std::vector<HudWaypointBand> mStyleBands{};
    };
    struct HudCameraItem {
        bool mHeld{};
        std::uint64_t mCaptureSequence{};
        double mStartedAt{};
        double mSimulationSeconds{};
        float mBarsDuration{};
        float mBarsRatio{};
        float mShutterDuration{};
        float mShutterRatio{};
        float mPictureDuration{};
        float mSlideDuration{};
        std::optional<content::TextureRef> mPhoto{};
    };
    struct HudPresentationState {
        std::optional<HudVehicle> mVehicle{};
        HudGameMode mMode{};
        HudGameMode mWorldMode{};
        HudPointer mPointerMode{};
        HudAimItem mHeldItem{};
        bool mPlayerPresent{ true };
        bool mPlayerRemoved{};
        bool mClassic{ true };
        bool mBreathing{};
        bool mFreeAim{};
        bool mUsingHeldItem{};
        bool mChargedProjectile{};
        bool mShowHealth{ true };
        bool mShowHunger{ true };
        bool mShowProgress{ true };
        bool mShowCrosshair{ true };
        bool mShowIndicator{ true };
        bool mShowEffects{ true };
        bool mShowLocator{ true };
        bool mFancyGraphics{ true };
        bool mHitInRange{ true };
        bool mEditingHud{};
        float mPreviousHealth{};
        float mFreeze{};
        float mJumpCharge{};
        float mAmbient{};
        float mBreakProgress{};
        int mTouchDpi{ 96 };
        float mSafeZoneX{ 1.f };
        float mScreenPositionX{};
        bool mLeftHanded{};
        bool mUsesController{};
        float mReservedLeftPixels{};
        float mSafeTopPixels{};
        bool mReserveHeartRows{ true };
        std::optional<std::uint16_t> mReservedHeartRows{};
        std::int32_t mHurtTicks{};
        glm::vec2 mPointer{};
        double mVerticalFovDegrees{ 70. };
        std::optional<std::array<glm::dvec3, 2>> mVerticalFrustumNormals{};
        std::optional<glm::vec2> mFocusCenter{};
        glm::dvec3 mPlayerPosition{};
        glm::dvec3 mCameraForward{ 0., 0., 1. };
        double mCameraY{};
        std::string mLocatorBackground{ "textures/ui/locator_bar_background" };
        std::vector<HudWaypoint> mWaypoints{};
        HudCameraItem mCamera{};
    };
} // namespace perlin::ui::engine
