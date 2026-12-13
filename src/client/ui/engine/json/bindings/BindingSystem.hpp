#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    struct BindingPass {
        std::size_t mControllerReads{};
        std::size_t mViewReads{};
        std::size_t mContextBuilds{};
        std::size_t mEvaluations{};
        std::size_t mBagWrites{};
        std::size_t mPropertyWrites{};
        std::size_t mLayoutInvalidations{};
        std::size_t mInvalidRecords{};
        bool mWorkLimited{};
    };
    enum class ControllerTextEncoding {
        Literal,
        JsonDocument
    };
    class BindingSystem {
    public:
        explicit BindingSystem(
            ControlTree& tree, UiBehaviourSwitches switches = {},
            ControllerTextEncoding encoding = ControllerTextEncoding::Literal
        );
        void invalidate();
        [[nodiscard]] BindingPass update(IScreenLogic& logic, std::uint64_t sinceIdentity = 0);

    private:
        enum class Condition {
            Dirty,
            DirtyVisible,
            Once,
            Always,
            WhileVisible,
            VisibilityChanged
        };
        struct Slot {
            ControlIndex mOwner{}, mSource{ NoControl };
            std::uint64_t mIdentity{};
            std::uint64_t mSourceIdentity{};
            std::uint32_t mCollectionHash{};
            bool mRowMetadata{};
            BindingType mType{};
            Condition mCondition{};
            std::string mTarget{}, mCollection{}, mPrefix{}, mDirect{};
            std::shared_ptr<const ExprProgram> mProgram{};
            std::vector<std::string> mInputs{};
            std::vector<std::uint64_t> mRevisions{};
            std::vector<DefValue> mLastInputs{};
            bool mNative{}, mDone{}, mSeen{}, mEligible{}, mQueued{};
        };
        struct Visibility {
            std::uint64_t mIdentity{};
            bool mDirty{};
            bool mCurrent{}, mChanged{};
        };
        struct ControllerContext {
            ControlIndex mOwner{ NoControl };
            PropertyBag mBag{};
            std::size_t mCost{};
        };
        using Address = std::pair<ControlIndex, std::string>;
        ControlTree& mTree;
        UiBehaviourSwitches mSwitches{};
        ControllerTextEncoding mEncoding{};
        std::uint64_t mGeneration{};
        std::vector<Slot> mSlots{};
        std::vector<ControlIndex> mOrder{};
        std::vector<Visibility> mVisibility{};
        std::map<Address, std::vector<std::size_t>> mObservers{};
        std::vector<std::size_t> mQueue{};
        std::size_t mInvalid{};
        std::size_t mEdgesRemaining{};
        bool mLimited{};
        bool mInvalidated{ true };
        void rebuild();
        void enqueue(std::size_t index);
        void apply(Slot& slot, const DefValue& value, BindingPass& pass, ControllerContext& context);
        void evaluateLocal(Slot& slot, BindingPass& pass, ControllerContext& context);
    };
} // namespace perlin::ui::engine::json
