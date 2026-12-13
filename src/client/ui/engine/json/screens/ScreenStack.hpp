#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include <cstddef>
#include <span>
#include <vector>
namespace perlin::ui::engine::json {
    struct ScreenPolicy {
        bool mOnlyTop{ true };
        bool mGameBehind{ true };
        bool mAbsorbs{ true };
        bool mMenu{ true };
        bool mTelemetry{ true };
        bool mForceBelow{};
        bool mDrawsLast{};
        bool mModal{};
        bool mAlwaysInput{};
        bool mLowFrequency{};
        bool mCloseOnHurt{};
        bool mCache{};
        bool mNotFlushable{};
        bool mStealMouse{};
        bool mPocketToast{};
        bool mGamepadCursor{};
        bool mDeflection{};
        bool mImmediate{};
        bool mSkipAutomation{};
        double mScrollDelta{};
        static ScreenPolicy read(const ControlTree& tree);
    };
    struct StackEntry {
        ScreenPolicy mPolicy{};
        bool mExiting{};
        bool mEntering{};
    };
    struct ScreenOrder {
        std::vector<std::size_t> mDraw{};
        std::vector<std::size_t> mInput{}, mOtherInput{};
        std::size_t mFlarialSlot{};
    };
    class ScreenStack {
    public:
        static ScreenOrder order(std::span<const StackEntry> entries, const UiBehaviourSwitches& switches);
    };
} // namespace perlin::ui::engine::json
