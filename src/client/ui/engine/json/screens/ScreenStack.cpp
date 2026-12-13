#include "client/ui/engine/json/screens/ScreenStack.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <variant>
namespace perlin::ui::engine::json {
    ScreenPolicy ScreenPolicy::read(const ControlTree& tree) {
        ScreenPolicy p;
        auto flag = [&](std::string_view key, bool fallback = false) {
            auto v = tree.property(tree.root(), key);
            auto b = std::get_if<bool>(v.scalar());
            return b ? *b : fallback;
        };
        p.mOnlyTop = flag("render_only_when_topmost", true);
        p.mGameBehind = flag("render_game_behind", true);
        p.mAbsorbs = flag("absorbs_input", true);
        p.mMenu = flag("is_showing_menu", true);
        p.mTelemetry = flag("send_telemetry", true);
        p.mForceBelow = flag("force_render_below");
        p.mDrawsLast = flag("screen_draws_last");
        p.mModal = flag("is_modal");
        p.mAlwaysInput = flag("always_accepts_input");
        p.mLowFrequency = flag("low_frequency_rendering");
        p.mCloseOnHurt = flag("close_on_player_hurt");
        p.mCache = flag("cache_screen");
        p.mNotFlushable = flag("screen_not_flushable");
        p.mStealMouse = flag("should_steal_mouse");
        p.mPocketToast = flag("use_custom_pocket_toast");
        p.mGamepadCursor = flag("gamepad_cursor");
        p.mDeflection = flag("gamepad_cursor_deflection_mode");
        p.mImmediate = flag("load_screen_immediately");
        p.mSkipAutomation = flag("should_be_skipped_during_automation");
        auto delta = tree.property(tree.root(), "vertical_scroll_delta");
        if (auto n = std::get_if<double>(delta.scalar()); n && std::isfinite(*n))
            p.mScrollDelta = *n;
        else if (auto i = std::get_if<std::int64_t>(delta.scalar()))
            p.mScrollDelta = static_cast<double>(*i);
        return p;
    }
    ScreenOrder ScreenStack::order(std::span<const StackEntry> entries, const UiBehaviourSwitches& switches) {
        ScreenOrder result;
        if (entries.empty()) return result;
        auto top = entries.size() - 1;
        while (top > 0 && entries[top].mPolicy.mForceBelow)
            --top;
        auto first = entries.size() - 1;
        while (first > 0 && entries[first].mPolicy.mGameBehind)
            --first;
        for (bool late : { false, true }) {
            if (late) result.mFlarialSlot = result.mDraw.size();
            for (std::size_t i = late ? 0 : first; i < entries.size(); ++i) {
                const auto& e = entries[i];
                if (e.mPolicy.mDrawsLast != late) continue;
                if (e.mPolicy.mOnlyTop && i < top && !entries[i + 1].mExiting && !(e.mExiting && entries[i + 1].mEntering))
                    continue;
                result.mDraw.push_back(i);
            }
        }
        bool blocked{};
        for (std::size_t n = entries.size(); n > 0; --n) {
            const auto i = n - 1;
            const auto& e = entries[i];
            if (e.mExiting) continue;
            if (result.mInput.empty() || e.mPolicy.mAlwaysInput) {
                result.mInput.push_back(i);
                if (!blocked || switches.mUnverifiedInputUsesMenuRouting) result.mOtherInput.push_back(i);
            }
            blocked |= e.mPolicy.mModal || e.mPolicy.mAbsorbs;
        }
        return result;
    }
} // namespace perlin::ui::engine::json
