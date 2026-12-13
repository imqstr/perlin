#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/vec2.hpp>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    void ControlNode::refreshBase() {
        const auto field = [this](std::string_view key) {
            auto it = this->mProperties.find(key);
            return it == this->mProperties.end() ? DefValue{} : it->second;
        };
        const auto visible = field("visible"), enabled = field("enabled"), alpha = field("alpha"), layer = field("layer");
        const auto* visibleValue = std::get_if<bool>(visible.scalar());
        this->mVisible = !visibleValue || *visibleValue;
        const auto* enabledValue = std::get_if<bool>(enabled.scalar());
        this->mEnabled = !enabledValue || *enabledValue;
        if (const auto* f = std::get_if<double>(alpha.scalar()))
            this->mAlpha = *f;
        else if (const auto* i = std::get_if<std::int64_t>(alpha.scalar()))
            this->mAlpha = static_cast<double>(*i);
        else
            this->mAlpha = 1.0;
        const auto* i = std::get_if<std::int64_t>(layer.scalar());
        this->mLayer = i ? *i : 0;
    }
    ControlTree::ControlTree(std::shared_ptr<const DefSet> definitions, UiBehaviourSwitches switches)
        : mDefinitions(std::move(definitions)), mSwitches(switches) {
    }
    DefValue ControlTree::property(ControlIndex index, std::string_view key) const {
        if (!this->alive(index)) return {};
        const auto& fields = this->node(index).mProperties;
        auto it = fields.find(key);
        return it == fields.end() ? DefValue{} : it->second;
    }
    bool ControlTree::setProperty(ControlIndex index, std::string_view key, DefValue value) {
        if (!this->alive(index) || this->property(index, key) == value) return false;
        auto& n = this->node(index);
        n.mProperties[std::string(key)] = std::move(value);
        if (key == "collection_index") {
            n.mInheritsCollectionIndex = false;
            const auto field = this->property(index, key);
            const auto* i = std::get_if<std::int64_t>(field.scalar());
            n.mCollectionIndex =
                i && *i >= 0 && *i <= std::numeric_limits<std::int32_t>::max() ? static_cast<std::int32_t>(*i) : -1;
        }
        if (key == "collection_name") {
            n.mInheritsCollectionName = false;
            auto name = this->property(index, key);
            n.mCollectionName = name.string() ? *name.string() : std::string{};
        }
        if (this->mExpansion.contains(index)
            && (key == "factory" || key == "control_ids" || key == "control_name" || key == "grid_item_template"
                || key == "factory_variables" || key == "max_children_size" || key == "insert_location"
                || key == "collection_name"))
            this->refreshExpansion(index);
        if (key == "anims") ++this->mAnimationRevision;
        n.mBindingsDirty = true;
        ++n.mValueVersions[std::string(key)];
        n.refreshBase();
        refreshComponents(this->mTables, index, n.mComponents, n.mProperties);
        n.mLayoutDirty = true;
        n.mDrawDirty = true;
        if (key == "grid_dimensions" || key == "grid_dimension_binding" || key == "maximum_grid_items"
            || key == "grid_item_template" || key == "grid_rescaling_type" || key == "grid_fill_direction")
            this->mPendingGridSizes.insert(index);
        return true;
    }
    void ControlTree::bindingWrote(ControlIndex index, std::string_view key) {
        if ((key != "#anchored_offset_value_x" && key != "#anchored_offset_value_y") || !this->alive(index)) return;
        auto& node = this->node(index);
        auto enabled = this->property(index, "use_anchored_offset");
        const auto flag = std::get_if<bool>(enabled.scalar());
        if (!flag || !*flag) return;
        glm::vec2 fractions{};
        for (int a{}; a < 2; ++a) {
            auto it = node.mBag.find(a ? "#anchored_offset_value_y" : "#anchored_offset_value_x");
            if (it == node.mBag.end()) continue;
            if (auto value = std::get_if<double>(it->second.scalar())) fractions[a] = static_cast<float>(*value);
            if (auto value = std::get_if<std::int64_t>(it->second.scalar())) fractions[a] = static_cast<float>(*value);
            if (!std::isfinite(fractions[a])) fractions[a] = 0.f;
        }
        if (node.mBoundAnchorFraction == fractions) return;
        node.mBoundAnchorFraction = fractions;
        node.mLayoutDirty = true;
    }
    bool ControlTree::setBagValue(ControlIndex index, std::string_view key, DefValue value) {
        if (!this->alive(index)) return false;
        auto& n = this->node(index);
        auto it = n.mBag.find(key);
        if (it != n.mBag.end() && it->second == value) return false;
        n.mBag[std::string(key)] = std::move(value);
        ++n.mBagVersion;
        n.mBindingsDirty = true;
        ++n.mValueVersions[std::string(key)];
        if (n.mType == ControlType::Grid) {
            const auto binding = this->property(index, "grid_dimension_binding");
            if (binding.string() && *binding.string() == key) this->mPendingGridSizes.insert(index);
        }
        return true;
    }
    PropertyBag ControlTree::scalarBag(ControlIndex index) const {
        PropertyBag bag;
        if (!this->alive(index)) return bag;
        const auto& n = this->node(index);
        bag.mCollectionName = n.mCollectionName;
        bag.mCollectionIndex = n.mCollectionIndex;
        for (const auto& [k, v] : n.mBag)
            if (v.scalar()) bag.mValues[fnv1a32Hash(k)] = *v.scalar();
        return bag;
    }
    void ControlTree::diagnostic(
        DefIssue issue, std::string_view name, std::string_view detail, const DefValue& input, const DefValue& resolved
    ) {
        ++this->mDiagnosticCount;
        ++this->mIssueCounts[issue];
        if (this->mDiagnostics.size() < 4096)
            this->mDiagnostics.push_back({ issue, std::string(name), std::string(detail), input, resolved });
    }
    void ControlTree::release(ControlIndex index) {
        eraseComponents(this->mTables, index);
        this->mExpansion.erase(index);
        this->mPendingGridSizes.erase(index);
        this->mNodes[index] = {};
        this->mFree.push_back(index);
    }
    void ControlTree::eraseSubtree(ControlIndex index) {
        if (!this->alive(index)) return;
        auto children = std::move(this->node(index).mChildren);
        for (auto child : children)
            this->eraseSubtree(child);
        this->release(index);
    }
    bool ControlTree::remove(ControlIndex index) {
        if (!this->alive(index)) return false;
        const auto parent = this->node(index).mParent;
        if (this->alive(parent)) {
            std::erase(this->node(parent).mChildren, index);
            if (auto it = this->mExpansion.find(parent); it != this->mExpansion.end()) {
                auto& expansion = it->second;
                if (std::erase(expansion.mRows, index)) expansion.mRowsStale = true;
            }
        } else
            this->mRoot = NoControl;
        this->eraseSubtree(index);
        this->markStructure(parent);
        return true;
    }
    void ControlTree::markStructure(ControlIndex index) {
        ++this->mGeneration;
        while (this->alive(index)) {
            auto& n = this->node(index);
            n.mDrawDirty = true;
            n.mLayoutDirty = true;
            index = n.mParent;
        }
    }
    void ControlTree::rollback(const Work& work) {
        for (auto it = work.mCreated.rbegin(); it != work.mCreated.rend(); ++it)
            this->release(*it);
    }
    bool ControlTree::build(std::string_view qualified, const UiGlobalVariables& native, const UiVariableScope& screen) {
        this->mDiagnostics.clear();
        this->mIssueCounts.clear();
        this->mDiagnosticCount = 0;
        this->mDropped = 0;
        this->mIgnored = 0;
        this->mUnexpandedChildLists = 0;
        if (!this->mDefinitions) return false;
        if (this->mDefinitions->controls().limited()) {
            this->diagnostic(DefIssue::Limit, qualified, "compiled controls");
            return false;
        }
        const auto* entry = this->mDefinitions->find(qualified);
        if (!entry) {
            this->diagnostic(DefIssue::MissingBase, qualified);
            return false;
        }
        DefResolver resolver{ *this->mDefinitions, this->mSwitches };
        auto previous = std::move(this->mGlobals);
        this->mGlobals = resolver.globals(native, screen);
        Work work;
        const auto root = this->create(work, NoControl, entry->mNamespace, std::string(qualified), {}, this->mGlobals, {}, {});
        if (root == NoControl || work.mFailed) {
            this->rollback(work);
            this->mGlobals = std::move(previous);
            return false;
        }
        this->eraseSubtree(this->mRoot);
        this->mRoot = root;
        this->markStructure(root);
        return true;
    }
} // namespace perlin::ui::engine::json
