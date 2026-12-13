#include "client/ui/engine/json/bindings/BindingSystem.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include "client/ui/engine/util/LenientJson.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        std::optional<DefValue> controllerValue(const UiValue& input, ControllerTextEncoding encoding) {
            constexpr std::size_t ValueLimit{ 64U << 10 };
            if (const auto* num = std::get_if<double>(&input); num && !std::isfinite(*num)) return {};
            const auto* text = std::get_if<std::string>(&input);
            if (!text) return DefValue(input);
            if (text->size() > ValueLimit) return {};
            if (encoding == ControllerTextEncoding::Literal) return DefValue(input);
            auto doc = LenientJson::parse(*text);
            if (!doc) return {};
            return DefValue::read(doc->root());
        }
        bool nativeTarget(const ControlNode& node, std::string_view key) {
            constexpr std::array Base{ "visible",
                                       "enabled",
                                       "alpha",
                                       "layer",
                                       "propagate_alpha",
                                       "clips_children",
                                       "allow_clipping",
                                       "clip_offset",
                                       "enable_scissor_test",
                                       "use_anchored_offset",
                                       "priority",
                                       "show_when_controls_are_hidden" };
            if (std::ranges::find(Base, key) != Base.end() || componentProperty(node.mComponents, key)) return true;
            const auto has = [&](ComponentKind kind) { return node.mComponents.test(static_cast<std::size_t>(kind)); };
            if (has(ComponentKind::TextEdit)) {
                constexpr std::array EditTargets{ "constrain_to_rect",    "enabled_newline",   "virtual_keyboard_buffer_control",
                                                  "place_holder_control", "can_be_deselected", "always_listening" };
                if (std::ranges::find(EditTargets, key) != EditTargets.end()) return true;
            }
            if (key == "collection_length")
                return has(ComponentKind::Collection) || has(ComponentKind::Grid) || has(ComponentKind::Factory);
            if (key == "toggle_state") return has(ComponentKind::Toggle);
            if (key == "slider_value") return has(ComponentKind::Slider);
            if (key == "grid_dimension_binding" || key == "grid_rescaling_type") return has(ComponentKind::Grid);
            if (key == "backup_font_type" || key == "font_size" || key == "line_padding") return has(ComponentKind::Text);
            return false;
        }
        std::optional<DefValue> readProperty(const ControlTree& tree, ControlIndex source, const std::string& key) {
            const auto& node = tree.node(source);
            const auto it = node.mBag.find(key);
            if (it != node.mBag.end()) return it->second;
            const auto field = std::string_view(key).substr(key.starts_with('#') ? 1 : 0);
            auto value = tree.property(source, field);
            if (node.mProperties.contains(field)) return value;
            return {};
        }
        std::uint64_t revision(const ControlNode& node, std::string_view key) {
            const auto lookup = [&](std::string_view name) {
                const auto it = node.mValueVersions.find(name);
                return it == node.mValueVersions.end() ? std::uint64_t{} : it->second;
            };
            return lookup(key) + (key.starts_with('#') ? lookup(key.substr(1)) : 0);
        }
    } // namespace
    void BindingSystem::enqueue(std::size_t index) {
        auto& slot = this->mSlots[index];
        if (slot.mEligible && !slot.mDone && !slot.mQueued) {
            this->mQueue.push_back(index);
            slot.mQueued = true;
        }
    }
    void BindingSystem::apply(Slot& slot, const DefValue& value, BindingPass& pass, ControllerContext& context) {
        auto notify = [&](const std::string& key) {
            const auto observers = this->mObservers.find({ slot.mOwner, key });
            if (observers != this->mObservers.end())
                for (auto index : observers->second) {
                    if (this->mEdgesRemaining == 0) {
                        pass.mWorkLimited = true;
                        break;
                    }
                    --this->mEdgesRemaining;
                    this->enqueue(index);
                }
        };
        auto& node = this->mTree.node(slot.mOwner);
        bool bindingsDirty = node.mBindingsDirty;
        if (!slot.mNative && this->mTree.setBagValue(slot.mOwner, slot.mTarget, value)) {
            ++pass.mBagWrites;
            if (context.mOwner == slot.mOwner) {
                const auto hash = fnv1a32Hash(slot.mTarget);
                auto& fields = context.mBag.mValues;
                if (auto old = fields.find(hash); old != fields.end()) {
                    const auto* text = std::get_if<std::string>(&old->second);
                    context.mCost -= sizeof(hash) + 1 + (text ? text->size() : 0);
                    fields.erase(old);
                }
                if (value.scalar()) {
                    fields.emplace(hash, *value.scalar());
                    context.mCost += sizeof(hash) + value.cost();
                }
            }
            notify(slot.mTarget);
        }
        if (!slot.mNative) this->mTree.bindingWrote(slot.mOwner, slot.mTarget);
        const auto field = slot.mNative ? slot.mTarget : slot.mTarget.substr(slot.mTarget.starts_with('#') ? 1 : 0);
        const bool wasDirty = node.mLayoutDirty;
        // A native slot writes the authored property it was compiled from. That is
        // the only path that marks the node's layout and draw state dirty, so a
        // gating property such as `visible` has to reach setProperty or ScreenDraw
        // keeps the cached pieces and repacks them unchanged.
        if (!slot.mRowMetadata && (slot.mNative || (nativeTarget(node, field) && !node.mExpressions.contains(field)))
            && this->mTree.setProperty(slot.mOwner, field, value)) {
            ++pass.mPropertyWrites;
            bindingsDirty |= field == "collection_name" || field == "collection_index";
            if (context.mOwner == slot.mOwner && (field == "collection_name" || field == "collection_index")) {
                context.mBag.mCollectionIndex = node.mCollectionIndex;
                context.mBag.mCollectionName = node.mCollectionName;
            }
            if (!wasDirty) ++pass.mLayoutInvalidations;
            notify(field);
        }
        node.mBindingsDirty = bindingsDirty;
    }
    void BindingSystem::evaluateLocal(Slot& slot, BindingPass& pass, ControllerContext& context) {
        if (!this->mTree.alive(slot.mSource)) return;
        const auto& node = this->mTree.node(slot.mSource);
        bool changed = !slot.mSeen;
        for (std::size_t i = 0; i < slot.mInputs.size(); ++i) {
            const auto version = revision(node, slot.mInputs[i]);
            changed |= version != slot.mRevisions[i];
            slot.mRevisions[i] = version;
        }
        if (!changed) return;
        slot.mSeen = true;
        if (!slot.mDirect.empty()) {
            ++pass.mViewReads;
            auto value = readProperty(this->mTree, slot.mSource, slot.mDirect);
            if (value) this->apply(slot, *value, pass, context);
            return;
        }
        PropertyBag bag;
        for (std::size_t i = 0; i < slot.mInputs.size(); ++i) {
            ++pass.mViewReads;
            auto value = readProperty(this->mTree, slot.mSource, slot.mInputs[i]);
            if (value && value->scalar())
                bag.mValues.emplace(slot.mProgram->bindingNames()[i], *value->scalar());
            else
                return;
        }
        ++pass.mEvaluations;
        if (const auto result = slot.mProgram->evaluate(bag, this->mSwitches))
            this->apply(slot, DefValue(*result), pass, context);
    }
    void BindingSystem::invalidate() {
        this->mInvalidated = true;
    }
    BindingPass BindingSystem::update(IScreenLogic& logic, std::uint64_t sinceIdentity) {
        if (this->mGeneration != this->mTree.generation()) this->rebuild();
        BindingPass pass;
        constexpr std::size_t MaxNotifications{ 262144 };
        this->mEdgesRemaining = MaxNotifications;
        pass.mInvalidRecords = this->mInvalid;
        pass.mWorkLimited = this->mLimited;
        for (const auto id : this->mOrder) {
            auto& state = this->mVisibility[id];
            auto& node = this->mTree.node(id);
            if (node.mIdentity <= sinceIdentity) continue;
            if (node.mInheritsCollectionName) node.mCollectionName = this->mTree.node(node.mParent).mCollectionName;
            if (node.mInheritsCollectionIndex) node.mCollectionIndex = this->mTree.node(node.mParent).mCollectionIndex;
            if (state.mIdentity != node.mIdentity) state = { node.mIdentity };
            const bool previous = state.mCurrent;
            state.mCurrent = node.mVisible && (node.mParent == NoControl || this->mVisibility[node.mParent].mCurrent);
            state.mChanged = previous != state.mCurrent;
            state.mDirty = this->mInvalidated || node.mBindingsDirty || state.mChanged
                           || (node.mParent != NoControl && this->mVisibility[node.mParent].mDirty);
            node.mBindingsDirty = false;
        }
        if (!sinceIdentity) this->mInvalidated = false;
        this->mQueue.clear();
        for (auto& slot : this->mSlots) {
            const auto& state = this->mVisibility[slot.mOwner];
            slot.mQueued = false;
            if (slot.mIdentity <= sinceIdentity) {
                slot.mEligible = false;
                continue;
            }
            switch (slot.mCondition) {
            case Condition::Always:
                slot.mEligible = true;
                break;
            case Condition::WhileVisible:
                slot.mEligible = state.mCurrent;
                break;
            case Condition::VisibilityChanged:
                slot.mEligible = state.mChanged;
                break;
            case Condition::DirtyVisible:
                slot.mEligible = state.mDirty && state.mCurrent;
                break;
            case Condition::Once:
            case Condition::Dirty:
                slot.mEligible = state.mDirty;
                break;
            }
        }
        using Request = std::tuple<BindingType, std::uint32_t, std::string, std::int32_t, std::uint32_t>;
        std::map<Request, std::optional<DefValue>> reads;
        ControllerContext context;
        std::size_t copyBudget{ 32U << 20 };
        for (auto& slot : this->mSlots) {
            if (!slot.mEligible || slot.mDone) continue;
            if (slot.mType == BindingType::View) {
                this->evaluateLocal(slot, pass, context);
                continue;
            }
            const auto& node = this->mTree.node(slot.mOwner);
            const bool collection = slot.mType == BindingType::Collection || slot.mType == BindingType::CollectionDetails;
            if (slot.mType == BindingType::Collection && node.mCollectionIndex < 0) continue;
            if (context.mOwner != slot.mOwner) {
                reads.clear();
                context.mOwner = slot.mOwner;
                context.mBag = this->mTree.scalarBag(slot.mOwner);
                ++pass.mContextBuilds;
                context.mCost = 1;
                for (const auto& [hash, v] : context.mBag.mValues) {
                    const auto* text = std::get_if<std::string>(&v);
                    context.mCost += sizeof(hash) + 1 + (text ? text->size() : 0);
                }
            }
            const auto index = collection ? node.mCollectionIndex : -1;
            const auto name = collection ? slot.mCollection : std::string{};
            if (slot.mRowMetadata) {
                if (slot.mDirect == "collection_name")
                    this->apply(slot, DefValue(UiValue(name)), pass, context);
                else {
                    DefValue::Array memberships;
                    std::map<std::string, std::int32_t, std::less<>> indices;
                    std::vector<std::string_view> order;
                    for (auto id = slot.mOwner; id != NoControl; id = this->mTree.node(id).mParent) {
                        const auto& member = this->mTree.node(id);
                        if (member.mCollectionIndex >= 0 && !member.mCollectionName.empty()) {
                            const auto [entry, inserted] = indices.try_emplace(member.mCollectionName, member.mCollectionIndex);
                            if (inserted) order.push_back(entry->first);
                        }
                    }
                    if (slot.mDirect == "collection_index") {
                        const auto match = indices.find(name);
                        const std::int64_t row = match == indices.end() ? -1 : match->second;
                        this->apply(slot, DefValue(UiValue(row)), pass, context);
                    } else {
                        if (!this->mSwitches.mCollectionMembershipNearestFirst) std::ranges::sort(order);
                        for (const auto collectionName : order) {
                            const auto row = indices.find(collectionName)->second;
                            DefValue nameValue{ UiValue(std::string(collectionName)) };
                            DefValue indexValue{ UiValue(static_cast<std::int64_t>(row)) };
                            if (this->mSwitches.mCollectionMembershipPairs) {
                                memberships.emplace_back(DefValue::Array{ std::move(nameValue), std::move(indexValue) });
                                continue;
                            }
                            DefValue::Object entry;
                            entry.emplace("collection_name", std::move(nameValue));
                            entry.emplace("collection_index", std::move(indexValue));
                            memberships.emplace_back(std::move(entry));
                        }
                        this->apply(slot, DefValue(std::move(memberships)), pass, context);
                    }
                }
                if (slot.mCondition == Condition::Once) slot.mDone = true;
                continue;
            }
            PropertyBag inputs;
            std::vector<DefValue> values;
            std::optional<DefValue> direct;
            for (const auto& input : slot.mInputs) {
                const auto hash = fnv1a32Hash(input);
                auto [it, inserted] = reads.try_emplace({ slot.mType, slot.mCollectionHash, name, index, hash });
                if (inserted) {
                    if (context.mCost > copyBudget) {
                        pass.mWorkLimited = true;
                        return pass;
                    }
                    copyBudget -= context.mCost;
                    auto bag = context.mBag;
                    bag.mValues.erase(hash);
                    logic.readBinding({ hash, slot.mType, index, name }, bag);
                    ++pass.mControllerReads;
                    if (auto scalar = bag.mValues.find(hash); scalar != bag.mValues.end()) {
                        if (const auto* text = std::get_if<std::string>(&scalar->second)) {
                            if (text->size() > copyBudget) {
                                pass.mWorkLimited = true;
                                return pass;
                            }
                            copyBudget -= text->size();
                        }
                        it->second = controllerValue(scalar->second, this->mEncoding);
                    }
                }
                direct = it->second;
                if (slot.mProgram) values.push_back(direct.value_or(DefValue{}));
                if (direct && direct->scalar() && slot.mProgram) inputs.mValues.emplace(hash, *direct->scalar());
            }
            if (slot.mProgram) {
                if (slot.mSeen && slot.mLastInputs == values) continue;
                slot.mSeen = true;
                slot.mLastInputs = std::move(values);
                ++pass.mEvaluations;
                if (const auto result = slot.mProgram->evaluate(inputs, this->mSwitches))
                    this->apply(slot, DefValue(*result), pass, context);
            } else if (direct)
                this->apply(slot, *direct, pass, context);
            if (slot.mCondition == Condition::Once) slot.mDone = true;
        }
        const auto limit = std::min(MaxNotifications, this->mSlots.size() * 4 + 1);
        for (std::size_t i = 0; i < this->mQueue.size(); ++i) {
            if (i >= limit) {
                pass.mWorkLimited = true;
                break;
            }
            auto& slot = this->mSlots[this->mQueue[i]];
            slot.mQueued = false;
            if (!slot.mDone) this->evaluateLocal(slot, pass, context);
        }
        return pass;
    }
} // namespace perlin::ui::engine::json
