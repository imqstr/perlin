#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/input/EditBuffer.hpp"
#include <cstdint>
#include <map>
#include <optional>
namespace perlin::ui::engine::json {
    class EditBoxInput {
    public:
        explicit EditBoxInput(UiBehaviourSwitches switches) : mSwitches(switches) {
        }
        ViewRequestBits focus(ControlTree& tree, ControlIndex target, IScreenLogic& logic, InputMode mode);
        ViewRequestBits text(ControlTree& tree, ControlIndex target, const UiInputEvent& input, IScreenLogic& logic);
        ViewRequestBits key(ControlTree& tree, ControlIndex target, EditCommand command, IScreenLogic& logic, InputMode mode);
        void sync(ControlTree& tree);
        [[nodiscard]] ControlIndex composing() const {
            return this->mComposing;
        }
        void cancelPending(ControlTree& tree);

    private:
        struct Session {
            std::uint64_t mIdentity{};
            EditBuffer mBuffer{};
            bool mFinished{};
            std::uint64_t mBagVersion{};
            ControlIndex mTextChild{ NoControl };
            ControlIndex mPlaceholder{ NoControl };
        };
        UiBehaviourSwitches mSwitches{};
        std::map<ControlIndex, Session> mSessions{};
        ControlIndex mSelected{ NoControl };
        ControlIndex mComposing{ NoControl };
        std::optional<std::uint64_t> mGeneration{};
        std::optional<std::uint64_t> mProjectedGeneration{};
        void prune(const ControlTree& tree);
        Session& session(ControlTree& tree, ControlIndex target, const EditRules& rules);
        void project(ControlTree& tree, ControlIndex target, Session& session);
    };
} // namespace perlin::ui::engine::json
