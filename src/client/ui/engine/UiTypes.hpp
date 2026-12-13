#pragma once
#include "client/ui/engine/content/TextureRef.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/HudSnapshot.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
namespace perlin::ui::engine {
    using NineSlice = content::NineSlice;
    using UiValue = std::variant<bool, std::int64_t, double, std::string>;
    using UiVariableScope = std::unordered_map<std::string, UiValue>;
    struct UiTextEnvironment;
    struct UiGlobalVariables {
        UiVariableScope mValues{};
        std::shared_ptr<const UiTextEnvironment> mText{};
        std::unordered_map<std::string, std::array<UiValue, 2>> mSizes{};
        bool operator==(const UiGlobalVariables&) const = default;
    };
    using UiTextureHandle = content::TextureRef;
    enum class UiBufferId : std::uint32_t {
    };
    enum class UiTextureId : std::uint32_t {
    };
    enum class UiScreenId : std::uint32_t {
    };
    enum class UiJobHandle : std::uint64_t {
    };
    enum class PreviewTicket : std::uint64_t {
    };
    enum class UiAssetStatus : std::uint8_t {
        Missing,
        Pending,
        Ready
    };
    struct UiRect {
        glm::vec2 mOrigin{};
        glm::vec2 mSize{};
    };
    struct UiPixelRect {
        glm::uvec2 mOrigin{};
        glm::uvec2 mSize{};
    };
    struct HudEffect {
        std::uint32_t mId{};
        std::int32_t mAmplifier{};
        std::int32_t mDurationTicks{};
        bool mAmbient{};
        bool mShowIcon{};
        bool mInfinite{};
        std::string mIconPath{};
    };
    struct MenuState;
    struct HudUiSettings;
    struct HudState {
        float mHealth{};
        float mMaxHealth{};
        float mAbsorption{};
        std::int32_t mFood{};
        float mSaturation{};
        std::int32_t mArmor{};
        std::int32_t mAir{};
        std::int32_t mMaxAir{};
        std::uint64_t mTick{};
        std::uint64_t mLastHurtTick{};
        bool mHardcore{};
        bool mFirstPerson{};
        bool mHideGui{};
        std::vector<HudEffect> mEffects{};
        std::shared_ptr<const HudUiSettings> mUi{};
        HudPresentationState mPresentation{};
        std::shared_ptr<const MenuState> mMenu{};
    };
    enum class InputMode : std::uint8_t {
        Mouse,
        Touch,
        Gamepad,
        Keyboard
    };
    enum class ButtonState : std::uint8_t {
        Up,
        Down
    };
    enum class TouchPhase : std::uint8_t {
        Begin,
        Move,
        End,
        Cancel
    };
    struct PointerMove {
        glm::vec2 mPosition{};
    };
    struct PointerButton {
        glm::vec2 mPosition{};
        std::uint32_t mButton{};
        ButtonState mState{};
    };
    struct PointerWheel {
        glm::vec2 mPosition{};
        glm::vec2 mDelta{};
    };
    struct TouchPoint {
        std::uint32_t mId{};
        glm::vec2 mPosition{};
        TouchPhase mPhase{};
    };
    struct MappedButton {
        std::uint32_t mId{};
        ButtonState mState{};
        InputMode mMode{};
    };
    struct TextInput {
        std::string mText{};
    };
    struct TextComposition {
        std::string mText{};
        std::uint32_t mSelectionStart{};
        std::uint32_t mSelectionLength{};
    };
    struct GamepadCursor {
        glm::vec2 mDeflection{};
    };
    using UiInputEvent = std::variant<
        PointerMove, PointerButton, PointerWheel, TouchPoint, MappedButton, TextInput, TextComposition, GamepadCursor>;
    struct UiFrameInputs {
        glm::uvec2 mExtent{};
        float mGuiScale{ 1.f };
        double mTimeSeconds{};
        float mDeltaSeconds{};
        const HudState* mHud{};
        std::shared_ptr<const UiGlobalVariables> mGlobals{};
    };
} // namespace perlin::ui::engine
