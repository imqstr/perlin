#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <string>
#include <string_view>
#include <unordered_map>
#include "client/ui/engine/util/UniqueFunction.hpp"
namespace perlin::ui::engine::json {
    enum class BindingType : std::uint8_t {
        Global,
        Collection,
        CollectionDetails,
        View,
        None
    };
    struct BindingKey {
        std::uint32_t mNameHash{};
        BindingType mType{};
        std::int32_t mCollectionIndex{ -1 };
        std::string_view mCollectionName{};
    };
    struct PropertyBag {
        std::unordered_map<std::uint32_t, UiValue> mValues{};
        std::int32_t mCollectionIndex{ -1 };
        std::string mCollectionName{};
    };
    enum class ScreenEventKind : std::uint8_t {
        ButtonInteracted,
        Button,
        Text,
        EditChanged,
        EditFinished,
        EditSelected,
        Toggle,
        SliderChanged,
        SliderFinished,
        SliderNotFinished,
        Animation,
        ClippedCollection,
        ClipState,
        Custom,
        RawInput,
        FocusMove,
        InputModeChanged,
        PointerHeld
    };
    struct ScreenEventData {
        ScreenEventKind mKind{};
        std::uint32_t mId{};
        std::uint32_t mFromButtonId{};
        ButtonState mPreviousState{};
        ButtonState mState{};
        bool mHandleDeselection{};
        bool mHandleSelection{};
        bool mInteracted{};
        glm::vec2 mCursor{};
        InputMode mInputMode{};
        UiValue mValue{};
        PropertyBag mBag{};
    };
    using ViewRequestBits = std::uint32_t;
    enum ViewRequest : ViewRequestBits {
        Refresh = 1,
        StartPointerHeld = 2,
        StopPointerHeld = 4,
        Refocus = 8,
        ConsumeQueue = 16,
        ConsumeDispatch = 32
    };
    struct ViewCommands {
        UniqueFunction<void(std::string_view)> mFocus{};
        UniqueFunction<void(std::string_view)> mOpenKeyboard{};
        UniqueFunction<void(std::string_view)> mScrollTo{};
        UniqueFunction<void(std::uint32_t)> mAnimationEvent{};
    };
    class IScreenLogic {
    public:
        virtual ~IScreenLogic() = default;
        [[nodiscard]] virtual bool alive() const = 0;
        virtual void tick() = 0;
        virtual void readBinding(const BindingKey& key, PropertyBag& out) = 0;
        virtual ViewRequestBits sendEvent(const ScreenEventData& event) = 0;
        virtual void setViewCommands(ViewCommands& commands) = 0;
        virtual void screenVariables(UiVariableScope& out) const = 0;
    };
} // namespace perlin::ui::engine::json
