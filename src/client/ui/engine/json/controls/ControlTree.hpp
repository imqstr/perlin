#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefMerger.hpp"
#include "client/ui/engine/json/defs/DefResolver.hpp"
#include "client/ui/engine/json/defs/DefSet.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>
namespace perlin::ui::engine::json {
    enum class FactoryDestination {
        Owner,
        Parent
    };
    struct ControlNode {
        ControlIndex mParent{ NoControl };
        std::vector<ControlIndex> mChildren{};
        std::string mName{}, mNamespace{}, mCollectionName{};
        std::int32_t mCollectionIndex{ -1 };
        ControlType mType{};
        ComponentMask mComponents{};
        DefValue::Object mProperties{}, mBag{}, mChildBag{};
        bool mInheritsCollectionName{};
        bool mInheritsCollectionIndex{};
        bool mBindingsDirty{ true };
        DefValue mBindings{};
        std::vector<BindingSlotDef> mBindingSlots{};
        const ControlDef* mDefinition{};
        const ControlDef* mInstance{};
        std::shared_ptr<const DefVariables> mAnimationScope{};
        ControlPrograms mExpressions{};
        ControlPrograms mBindingExpressions{};
        std::optional<glm::vec2> mBoundAnchorFraction{};
        std::uint64_t mBagVersion{};
        std::uint64_t mIdentity{}, mRowOwnerIdentity{};
        std::map<std::string, std::uint64_t, std::less<>> mValueVersions{};
        std::uint32_t mFirstInstance{}, mInstanceCount{};
        bool mVisible{ true }, mEnabled{ true };
        double mAlpha{ 1.0 };
        std::int64_t mLayer{};
        bool mLayoutDirty{ true }, mDrawDirty{ true };
        void refreshBase();
    };
    struct TreeDiagnostic {
        DefIssue mIssue{};
        std::string mControl{}, mDetail{};
        DefValue mInput{}, mResolved{};
    };
    struct CollectionRow {
        std::string mId{};
        DefValue::Object mBag{};
        bool operator==(const CollectionRow&) const = default;
    };
    class ControlTree {
        friend class AnimationSystem;

    public:
        ControlTree(std::shared_ptr<const DefSet> definitions, UiBehaviourSwitches switches = {});
        bool build(std::string_view qualified, const UiGlobalVariables& native = {}, const UiVariableScope& screen = {});
        [[nodiscard]] ControlIndex root() const {
            return this->mRoot;
        }
        [[nodiscard]] bool alive(ControlIndex index) const {
            return index < this->mNodes.size() && this->mNodes[index].mIdentity != 0;
        }
        [[nodiscard]] std::size_t capacity() const {
            return this->mNodes.size();
        }
        [[nodiscard]] std::uint64_t lastIdentity() const {
            return this->mNextIdentity;
        }
        [[nodiscard]] std::uint64_t generation() const {
            return this->mGeneration;
        }
        [[nodiscard]] ControlNode& node(ControlIndex index) {
            return this->mNodes.at(index);
        }
        [[nodiscard]] const ControlNode& node(ControlIndex index) const {
            return this->mNodes.at(index);
        }
        template <class Component>
        [[nodiscard]] const Component* component(ControlIndex index) const {
            return std::get<ComponentArray<Component>>(this->mTables).get(index);
        }
        [[nodiscard]] DefValue gridTemplateSize(ControlIndex owner) const;
        [[nodiscard]] DefValue property(ControlIndex index, std::string_view key) const;
        bool setProperty(ControlIndex index, std::string_view key, DefValue value);
        [[nodiscard]] DefValue animationDefinition(ControlIndex owner, const FlatDefinition& definition) const;
        [[nodiscard]] std::uint64_t animationRevision() const {
            return this->mAnimationRevision;
        }
        void refreshGridSizes();
        void setGridFitCount(ControlIndex index, std::size_t count);
        [[nodiscard]] bool hasAutomaticFitGrid() const;
        [[nodiscard]] bool hasPendingGridSizes() const {
            return !this->mPendingGridSizes.empty();
        }
        void bindingWrote(ControlIndex index, std::string_view key);
        bool setBagValue(ControlIndex index, std::string_view key, DefValue value);
        [[nodiscard]] PropertyBag scalarBag(ControlIndex index) const;
        [[nodiscard]] const auto& diagnostics() const {
            return this->mDiagnostics;
        }
        [[nodiscard]] std::size_t diagnosticCount() const {
            return this->mDiagnosticCount;
        }
        [[nodiscard]] std::size_t dropped() const {
            return this->mDropped;
        }
        [[nodiscard]] std::size_t unexpandedChildLists() const {
            return this->mUnexpandedChildLists;
        }
        [[nodiscard]] std::size_t ignored() const {
            return this->mIgnored;
        }
        [[nodiscard]] std::size_t issueCount(DefIssue issue) const {
            auto it = this->mIssueCounts.find(issue);
            return it == this->mIssueCounts.end() ? 0 : it->second;
        }
        [[nodiscard]] bool needsFactoryDestination(ControlIndex owner) const;
        void setFactoryDestination(ControlIndex owner, FactoryDestination destination);
        [[nodiscard]] ControlIndex factory(std::string_view name) const;
        [[nodiscard]] ControlIndex spawn(ControlIndex owner, std::string_view id = {}, const DefValue::Object& bag = {});
        bool remove(ControlIndex index);
        [[nodiscard]] bool hasRowTemplate(ControlIndex owner) const;
        bool rebuildCollection(ControlIndex owner, std::span<const CollectionRow> rows);

    private:
        struct Expansion {
            std::string mName{}, mTemplate{}, mCollectionName{};
            std::map<std::string, std::string, std::less<>> mIds{};
            DefVariables mVariables{};
            std::shared_ptr<const DefVariables> mShadowedKeyStrings{};
            std::vector<std::string> mCopies{};
            std::vector<ControlIndex> mRows{};
            std::vector<CollectionRow> mInputs{};
            std::size_t mMaximum{}, mGridFitCount{};
            std::optional<FactoryDestination> mDestination{};
            bool mAutomaticGrid{}, mFront{}, mFactory{}, mRowsStale{}, mValid{ true };
        };
        struct Visit {
            const DefValue::Object* mDefinition{};
            const DefValue::Object* mInstance{};
            const DefVariables* mFrame{};
            std::shared_ptr<const DefVariables> mShadowedKeyStrings{};
        };
        struct Work {
            std::vector<ControlIndex> mCreated{};
            std::vector<Visit> mPath{};
            std::size_t mCost{};
            bool mFailed{};
        };
        struct Item {
            std::string mCollection{};
            std::int32_t mIndex{ -1 };
            bool mDynamic{};
        };
        std::shared_ptr<const DefSet> mDefinitions{};
        UiBehaviourSwitches mSwitches{};
        DefVariables mGlobals{};
        std::vector<ControlNode> mNodes{};
        ComponentTables mTables{};
        std::vector<ControlIndex> mFree{};
        std::map<ControlIndex, Expansion> mExpansion{};
        std::set<ControlIndex> mPendingGridSizes{};
        std::vector<TreeDiagnostic> mDiagnostics{};
        std::map<DefIssue, std::size_t> mIssueCounts{};
        std::size_t mDiagnosticCount{}, mDropped{}, mIgnored{}, mUnexpandedChildLists{};
        ControlIndex mRoot{ NoControl };
        std::uint64_t mGeneration{};
        std::uint64_t mAnimationRevision{};
        std::uint64_t mNextIdentity{};
        ControlIndex appendNode(Work& work, ControlNode node);
        ControlIndex create(
            Work& work, ControlIndex parent, std::string_view ns, std::string key, const DefValue& body,
            const DefVariables& frame, const DefValue::Object& inherited, const Item& item
        );
        void specialize(
            ControlNode& node, const ResolvedControl& control, const ControlDef* base, const ControlDef* own, Work& work
        ) const;
        void diagnostic(
            DefIssue issue, std::string_view name, std::string_view detail = {}, const DefValue& input = {},
            const DefValue& resolved = {}
        );
        void release(ControlIndex index);
        void eraseSubtree(ControlIndex index);
        void rollback(const Work& work);
        void markStructure(ControlIndex index);
        ControlIndex expansionTarget(ControlIndex owner) const;
        void trimFactoryChildren(ControlIndex owner, ControlIndex target);
        void refreshExpansion(ControlIndex index);
        std::size_t gridItemCount(ControlIndex index) const;
        void initializeGrid(Work& work, ControlIndex index);
        void resizeGrid(ControlIndex index);
        bool rebuildRows(ControlIndex owner, std::span<const CollectionRow> rows, bool automatic);
        void prepareExpansion(ControlIndex index, const ResolvedControl& control);
        ControlIndex
        createRow(Work& work, ControlIndex owner, std::string_view id, const DefValue::Object& bag, const Item& item);
    };
} // namespace perlin::ui::engine::json
