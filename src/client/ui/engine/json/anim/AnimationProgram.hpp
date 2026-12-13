#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutAxis.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::json {
    struct AnimationProgram {
        UiAnimationSlot mSlot{};
        double mDuration{};
        std::optional<std::array<LayoutAxis, 2>> mFromAxes{}, mToAxes{};

        std::vector<UiAnimationSlot> mFrames{};
        DefValue mNext{};
        std::string mSpace{};
        std::string mDestroy{};
        std::uint32_t mPlay{}, mStart{}, mEnd{}, mReset{}, mResetName{};
        bool mResettable{ true }, mWaitVisible{}, mLoopForever{}, mNoFastForward{};
    };
    std::optional<UiCurve> animationCurve(std::string_view name, const UiBehaviourSwitches& switches);
    std::optional<AnimationProgram> compileAnimation(
        const DefValue& fields, std::string space, const UiBehaviourSwitches& switches, std::optional<UiAnimKind> fallback = {}
    );
    double animationSeconds(const DefValue& field, double fallback);
    std::string animationText(const DefValue& value);
    float animationNumber(const DefValue& value, float fallback);
} // namespace perlin::ui::engine::json
