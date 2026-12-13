#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefResolver.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        std::string text(const DefValue& v) {
            return v.string() ? *v.string() : std::string{};
        }
        std::int64_t integer(const DefValue& value, std::int64_t fallback) {
            const auto* i = std::get_if<std::int64_t>(value.scalar());
            return i ? *i : fallback;
        }
    } // namespace
    DefValue ControlTree::gridTemplateSize(ControlIndex owner) const {
        const auto found = this->mExpansion.find(owner);
        if (found == this->mExpansion.end() || found->second.mTemplate.empty()) return {};
        const auto& ref = found->second.mTemplate;
        const auto key = ref.find('@') == std::string::npos ? "@" + ref : ref;
        const DefResolver resolver{ *this->mDefinitions, this->mSwitches };
        const auto resolved =
            resolver.resolve(this->node(owner).mNamespace, key, DefValue(DefValue::Object{}), found->second.mVariables);
        return resolver.property(resolved, "size");
    }
    std::size_t ControlTree::gridItemCount(ControlIndex index) const {
        const auto mode = text(this->property(index, "grid_rescaling_type"));
        if (mode == "horizontal" || mode == "vertical")
            return static_cast<std::size_t>(
                std::clamp<std::int64_t>(integer(this->property(index, "maximum_grid_items"), 0), 0, 32769)
            );
        const auto fill = text(this->property(index, "grid_fill_direction"));
        if (fill == "horizontal" || fill == "vertical") return this->mExpansion.at(index).mGridFitCount;
        auto dimensions = this->property(index, "grid_dimensions");
        const auto key = this->property(index, "grid_dimension_binding");
        if (key.string()) {
            const auto& bag = this->node(index).mBag;
            const auto it = bag.find(*key.string());
            if (it != bag.end() && it->second.array()) dimensions = it->second;
        }
        auto a = dimensions.array();
        if (!a || a->size() != 2) return 0;
        const auto x = std::clamp<std::int64_t>(integer((*a)[0], 0), 0, 32769);
        const auto y = std::clamp<std::int64_t>(integer((*a)[1], 0), 0, 32769);
        return static_cast<std::size_t>(std::min<std::int64_t>(x * y, 32769));
    }
    void ControlTree::initializeGrid(Work& work, ControlIndex index) {
        if (this->node(index).mType != ControlType::Grid) return;
        auto& entry = this->mExpansion.at(index);
        if (entry.mTemplate.empty()) return;
        const auto& node = this->node(index);
        const auto length = fnv1a32Hash("#collection_length");
        if (!entry.mCollectionName.empty()
            && (!this->property(index, "collection_length").isNull()
                || std::ranges::any_of(node.mBindingSlots, [length](const auto& slot) {
                       return (slot.mOverride ? slot.mOverride : slot.mName) == length;
                   })))
            return;
        entry.mAutomaticGrid = true;
        const auto count = this->gridItemCount(index);
        if (count > 32768) {
            this->diagnostic(DefIssue::Limit, entry.mTemplate, "grid item count");
            return;
        }
        const auto ref = entry.mTemplate.find('@') == std::string::npos ? "@" + entry.mTemplate : entry.mTemplate;
        const auto space = this->node(index).mNamespace;
        const auto bag = this->node(index).mChildBag;
        for (std::size_t i{}; i < count; ++i) {
            const auto child = this->create(
                work,
                index,
                space,
                ref,
                DefValue(DefValue::Object{}),
                entry.mVariables,
                bag,
                { entry.mCollectionName, static_cast<std::int32_t>(i), true }
            );
            if (child == NoControl || work.mFailed) break;
            this->node(index).mChildren.push_back(child);
            this->node(child).mRowOwnerIdentity = this->node(index).mIdentity;
            entry.mRows.push_back(child);
            entry.mInputs.emplace_back();
        }
        entry.mRowsStale = false;
    }
    bool ControlTree::hasAutomaticFitGrid() const {
        return std::ranges::any_of(this->mExpansion, [&](const auto& entry) {
            if (!entry.second.mAutomaticGrid) return false;
            const auto rescale = text(this->property(entry.first, "grid_rescaling_type"));
            if (rescale == "horizontal" || rescale == "vertical") return false;
            const auto fill = text(this->property(entry.first, "grid_fill_direction"));
            return fill == "horizontal" || fill == "vertical";
        });
    }
    void ControlTree::setGridFitCount(ControlIndex index, std::size_t count) {
        const auto it = this->mExpansion.find(index);
        if (it == this->mExpansion.end() || !it->second.mAutomaticGrid || count == it->second.mGridFitCount) return;
        it->second.mGridFitCount = count;
        this->mPendingGridSizes.insert(index);
    }
    void ControlTree::refreshGridSizes() {
        while (!this->mPendingGridSizes.empty()) {
            const auto first = this->mPendingGridSizes.begin();
            const auto index = *first;
            this->mPendingGridSizes.erase(first);
            this->resizeGrid(index);
        }
    }
    void ControlTree::resizeGrid(ControlIndex index) {
        auto it = this->mExpansion.find(index);
        if (it == this->mExpansion.end() || !it->second.mAutomaticGrid) return;
        auto count = this->gridItemCount(index);
        if (count > 32768) {
            this->diagnostic(DefIssue::Limit, it->second.mTemplate, "grid item count");
            return;
        }
        std::vector<CollectionRow> rows(count);
        this->rebuildRows(index, rows, true);
    }
    bool ControlTree::needsFactoryDestination(ControlIndex owner) const {
        const auto it = this->mExpansion.find(owner);
        return it != this->mExpansion.end() && it->second.mFactory && !it->second.mDestination;
    }
    void ControlTree::setFactoryDestination(ControlIndex owner, FactoryDestination destination) {
        if (this->needsFactoryDestination(owner)) this->mExpansion.at(owner).mDestination = destination;
    }
    ControlIndex ControlTree::expansionTarget(ControlIndex owner) const {
        return this->mExpansion.at(owner).mDestination == FactoryDestination::Parent ? this->node(owner).mParent : owner;
    }
    ControlIndex ControlTree::factory(std::string_view name) const {
        for (const auto& [index, entry] : this->mExpansion)
            if (entry.mValid && entry.mFactory && entry.mName == name) return index;
        return NoControl;
    }
    void ControlTree::prepareExpansion(ControlIndex index, const ResolvedControl& control) {
        const auto& n = this->node(index);
        const bool factory = n.mComponents.test(static_cast<std::size_t>(ComponentKind::Factory));
        const bool grid = n.mComponents.test(static_cast<std::size_t>(ComponentKind::Grid));
        const bool collection = n.mComponents.test(static_cast<std::size_t>(ComponentKind::Collection));
        if (!factory && !grid && !collection) return;
        auto& expansion = this->mExpansion[index];
        expansion.mVariables = control.mVariables;
        this->refreshExpansion(index);
    }
    void ControlTree::refreshExpansion(ControlIndex index) {
        const auto& n = this->node(index);
        const auto raw = this->property(index, "factory");
        const bool factory = n.mComponents.test(static_cast<std::size_t>(ComponentKind::Factory));
        const bool grid = n.mComponents.test(static_cast<std::size_t>(ComponentKind::Grid));
        const auto field = [&](std::string_view key) { return raw.object() ? raw.get(key) : this->property(index, key); };
        auto& e = this->mExpansion.at(index);
        e.mRowsStale = true;
        e.mValid = true;
        e.mIds.clear();
        e.mCopies.clear();
        e.mFactory = factory;
        e.mCollectionName = n.mCollectionName;
        e.mName = raw.object() ? text(raw.get("name")) : n.mName;
        if (factory && e.mName.empty()) {
            e.mValid = false;
            this->diagnostic(DefIssue::ValueMissing, n.mName, "factory name");
            return;
        }
        e.mTemplate = text(grid ? this->property(index, "grid_item_template") : field("control_name"));
        const auto ids = field("control_ids");
        if (ids.object())
            for (const auto& [id, value] : *ids.object()) {
                if (!value.string()) {
                    this->diagnostic(DefIssue::ValueMissing, n.mName, "factory control id");
                    continue;
                }
                e.mIds.emplace(id, *value.string());
            }
        const auto maximum = field("max_children_size");
        e.mMaximum = maximum.isUnsignedInteger() ? 0 : static_cast<std::size_t>(std::max<std::int64_t>(0, integer(maximum, 0)));
        e.mFront = text(field("insert_location")) == "front";
        const auto variables = field("factory_variables");
        if (!variables.isNull() && !variables.array()) this->diagnostic(DefIssue::InvalidDocument, n.mName, "factory_variables");
        if (variables.array())
            for (const auto& var : *variables.array()) {
                if (!var.string() || !var.string()->starts_with('$')) {
                    this->diagnostic(DefIssue::InvalidDocument, n.mName, "factory variable name");
                    continue;
                }
                e.mCopies.push_back(*var.string());
            }
    }
    ControlIndex ControlTree::createRow(
        Work& work, ControlIndex owner, std::string_view id, const DefValue::Object& supplied, const Item& item
    ) {
        const auto& e = this->mExpansion.at(owner);
        auto ref = e.mTemplate;
        if (!id.empty() && !e.mIds.empty()) {
            auto found = e.mIds.find(id);
            if (found == e.mIds.end()) {
                this->diagnostic(DefIssue::MissingBase, this->node(owner).mName, id);
                return NoControl;
            }
            ref = found->second;
        }
        if (ref.empty()) {
            this->diagnostic(DefIssue::MissingBase, this->node(owner).mName, "item template");
            return NoControl;
        }
        if (ref.find('@') == ref.npos) ref = "@" + ref;
        const auto ns = this->node(owner).mNamespace;
        auto bag = this->node(owner).mChildBag;
        if (!e.mValid) return NoControl;
        auto variables = e.mFactory ? this->mGlobals : e.mVariables;
        if (e.mFactory)
            for (const auto& var : e.mCopies) {
                auto it = e.mVariables.find(var);
                if (it == e.mVariables.end()) it = e.mVariables.find(var + "|default");
                if (it != e.mVariables.end()) variables[var] = it->second;
            }
        for (const auto& [k, v] : supplied) {
            if (k.starts_with('$'))
                variables[k] = v;
            else
                bag[k] = v;
        }
        const auto target = this->expansionTarget(owner);
        if (!this->alive(target)) return NoControl;
        for (auto ancestor = target; ancestor != NoControl; ancestor = this->node(ancestor).mParent) {
            if (work.mPath.size() >= 96) {
                this->diagnostic(DefIssue::Limit, ref, "dynamic subtree depth");
                return NoControl;
            }
            work.mPath.emplace_back();
        }
        if (!e.mFactory && !work.mPath.empty()) {
            work.mPath.front().mFrame = e.mShadowedKeyStrings.get();
            work.mPath.back().mShadowedKeyStrings = e.mShadowedKeyStrings;
        }
        const auto dropped = this->mDropped, unexpanded = this->mUnexpandedChildLists;
        const auto index = this->create(work, target, ns, std::move(ref), DefValue(DefValue::Object{}), variables, bag, item);
        work.mPath.clear();
        if (this->mDropped != dropped || this->mUnexpandedChildLists != unexpanded) work.mFailed = true;
        return index;
    }
    ControlIndex ControlTree::spawn(ControlIndex owner, std::string_view id, const DefValue::Object& bag) {
        auto it = this->mExpansion.find(owner);
        if (it == this->mExpansion.end() || !it->second.mFactory) return NoControl;
        auto& e = it->second;
        Work work;
        auto index = this->createRow(work, owner, id, bag, { e.mCollectionName, -1, true });
        if (index == NoControl || work.mFailed) {
            this->rollback(work);
            return NoControl;
        }
        const auto target = this->expansionTarget(owner);
        auto& children = this->node(target).mChildren;
        if (e.mFront)
            children.insert(children.begin(), index);
        else
            children.push_back(index);
        this->setFactoryDestination(owner, FactoryDestination::Owner);
        this->trimFactoryChildren(owner, target);
        this->markStructure(target);
        return index;
    }
    bool ControlTree::hasRowTemplate(ControlIndex owner) const {
        const auto it = this->mExpansion.find(owner);
        return it != this->mExpansion.end() && it->second.mValid && (!it->second.mTemplate.empty() || !it->second.mIds.empty());
    }
    void ControlTree::trimFactoryChildren(ControlIndex owner, ControlIndex target) {
        auto& e = this->mExpansion.at(owner);
        auto& children = this->node(target).mChildren;
        if (e.mMaximum && children.size() > e.mMaximum) {
            auto first = e.mFront ? children.begin() + static_cast<std::ptrdiff_t>(e.mMaximum) : children.begin();
            auto last = e.mFront ? children.end() : children.end() - static_cast<std::ptrdiff_t>(e.mMaximum);
            std::unordered_set<ControlIndex> evicted(first, last);
            children.erase(first, last);
            if (std::erase_if(e.mRows, [&](auto row) { return evicted.contains(row); })) e.mRowsStale = true;
            for (auto child : evicted)
                this->eraseSubtree(child);
        }
    }
    bool ControlTree::rebuildCollection(ControlIndex owner, std::span<const CollectionRow> rows) {
        return this->rebuildRows(owner, rows, false);
    }
    bool ControlTree::rebuildRows(ControlIndex owner, std::span<const CollectionRow> rows, bool automatic) {
        auto it = this->mExpansion.find(owner);
        if (it == this->mExpansion.end()) return false;
        auto& e = it->second;
        auto count = rows.size();
        if (e.mMaximum) count = std::min(count, e.mMaximum);
        const auto& node = this->node(owner);
        if (node.mComponents.test(static_cast<std::size_t>(ComponentKind::Grid))) {
            const auto max = this->property(owner, "maximum_grid_items");
            const auto limit = integer(max, -1);
            if (!automatic && limit >= 0) count = std::min(count, static_cast<std::size_t>(limit));
            auto dims = this->property(owner, "grid_dimensions");
            const auto binding = this->property(owner, "grid_dimension_binding");
            if (binding.string()) {
                auto dim = node.mBag.find(*binding.string());
                if (dim != node.mBag.end() && dim->second.array()) dims = dim->second;
            }
            auto rescale = text(this->property(owner, "grid_rescaling_type"));
            const auto fill = text(this->property(owner, "grid_fill_direction"));
            if (rescale != "horizontal" && rescale != "vertical" && fill != "horizontal" && fill != "vertical" && dims.array()
                && dims.array()->size() == 2) {
                const auto a = integer((*dims.array())[0], -1), b = integer((*dims.array())[1], -1);
                if (a >= 0 && b >= 0) {
                    auto x = static_cast<std::size_t>(std::min<std::int64_t>(a, 32768)),
                         y = static_cast<std::size_t>(std::min<std::int64_t>(b, 32768));
                    count = std::min(count, x * y);
                }
            }
        }
        if (count > 32768) {
            this->diagnostic(DefIssue::Limit, node.mName, "collection size");
            return false;
        }
        const auto ownerIdentity = node.mIdentity;
        if (std::erase_if(e.mRows, [&](auto row) {
                return !this->alive(row) || this->node(row).mRowOwnerIdentity != ownerIdentity;
            }))
            e.mRowsStale = true;
        if (!this->alive(this->expansionTarget(owner))) return false;
        std::size_t prefix{};
        while (!e.mRowsStale && prefix < count && prefix < e.mInputs.size() && rows[prefix] == e.mInputs[prefix])
            ++prefix;
        if (prefix == count && count == e.mRows.size()) {
            e.mAutomaticGrid = automatic;
            return true;
        }
        Work work;
        std::vector<ControlIndex> added;
        for (std::size_t i = prefix; i < count; ++i) {
            auto index = this->createRow(
                work, owner, rows[i].mId, rows[i].mBag, { e.mCollectionName, static_cast<std::int32_t>(i), true }
            );
            if (index == NoControl || work.mFailed) {
                this->rollback(work);
                return false;
            }
            added.push_back(index);
        }
        const auto target = this->expansionTarget(owner);
        auto& children = this->node(target).mChildren;
        const std::unordered_set<ControlIndex> oldRows(e.mRows.begin(), e.mRows.end());
        std::erase_if(children, [&](auto i) { return oldRows.contains(i); });
        for (auto i = prefix; i < e.mRows.size(); ++i)
            this->eraseSubtree(e.mRows[i]);
        e.mAutomaticGrid = automatic;
        e.mRowsStale = false;
        e.mRows.resize(prefix);
        for (auto index : added)
            this->node(index).mRowOwnerIdentity = ownerIdentity;
        e.mRows.insert(e.mRows.end(), added.begin(), added.end());
        children.insert(e.mFront ? children.begin() : children.end(), e.mRows.begin(), e.mRows.end());
        e.mInputs.assign(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(count));
        this->setFactoryDestination(owner, FactoryDestination::Owner);
        this->trimFactoryChildren(owner, target);
        this->markStructure(target);
        return true;
    }
} // namespace perlin::ui::engine::json
