#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/draw/ScreenDraw.hpp"
#include "client/ui/engine/json/anim/AnimationProgram.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefSet.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::json {
    class AnimationSystem {
    public:
        AnimationSystem(
            ControlTree& tree, const DefSet& definitions, LayoutEngine& layout, IScreenLogic& logic, IUiSoundSink& sounds,
            UiBehaviourSwitches switches = {}
        );
        ViewRequestBits update(const UiFrameInputs& frame, bool screenVisible);
        ViewRequestBits update(double now, bool screenVisible);
        void markRendered(double now, const draw::ScreenDraw& draw);
        bool beginExit(double now, bool popping);
        [[nodiscard]] bool exiting() const;
        void trigger(std::uint32_t nameHash, double now);
        void sound(ControlIndex owner, std::string_view eventType, std::uint32_t button, double now, InputMode mode);
        [[nodiscard]] draw::DrawAnimations drawAnimations() const;

    private:
        enum class Phase {
            Armed,
            Pending,
            Playing,
            Done
        };
        struct Track {
            AnimationProgram mInitial{}, mCurrent{};
            std::vector<AnimationProgram> mHeld{};
            std::optional<double> mPresentedAt{};
            Phase mPhase{ Phase::Pending };
            double mStart{};
        };
        struct Owner {
            std::uint64_t mIdentity{};
            std::vector<Track> mTracks{};
            std::map<std::size_t, double> mLastSounds{};
            DefValue mInput{};
            bool mSizeApplied{}, mClipApplied{};
        };
        struct Notice {
            ControlIndex mIndex{};
            std::uint64_t mIdentity{};
            std::uint32_t mEvent{};
            double mTime{};
            ControlIndex mDestroy{ NoControl };
            std::uint64_t mDestroyIdentity{};
        };
        ControlTree& mTree;
        const DefSet& mDefinitions;
        LayoutEngine& mLayout;
        IScreenLogic& mLogic;
        IUiSoundSink& mSounds;
        UiBehaviourSwitches mSwitches{};
        std::uint64_t mGeneration{}, mRevision{};
        std::map<ControlIndex, Owner> mOwners{};
        std::vector<UiAnimationSlot> mSlots{};
        std::vector<std::uint16_t> mHeads{};
        std::vector<Notice> mNotices{};
        std::size_t mCompileBudget{};
        std::map<std::string, ControlIndex, std::less<>> mNames{};
        bool mPreparedLayout{};
        bool mOutputsDirty{ true };
        bool mExiting{};
        void sync();
        std::optional<AnimationProgram> program(ControlIndex id, const DefValue& raw, std::string_view space);
        void advance(ControlIndex index, Track& track, double now, const UiFrameInputs* frame);
        ViewRequestBits step(double now, const UiFrameInputs* frame);
        void retain(Track& track, double end);
        void publish();
        void layout(ControlIndex index, Owner& owner, double now);
        void notice(ControlIndex index, std::uint32_t event, double time, std::string_view destroy = {});
    };
} // namespace perlin::ui::engine::json
