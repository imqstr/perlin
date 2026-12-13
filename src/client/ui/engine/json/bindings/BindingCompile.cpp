#include "client/ui/engine/json/bindings/BindingSystem.hpp"

#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t DependencyLimit{ 262144 };
        std::string fieldText(const DefValue& record, std::string_view key) {
            const auto v = record.get(key);
            return v.string() ? *v.string() : std::string{};
        }
        bool fieldFlag(const DefValue& record, std::string_view key) {
            const auto value = record.get(key);
            const auto* flag = std::get_if<bool>(value.scalar());
            return flag && *flag;
        }
    } // namespace
    BindingSystem::BindingSystem(ControlTree& tree, UiBehaviourSwitches switches, ControllerTextEncoding encoding)
        : mTree(tree), mSwitches(switches), mEncoding(encoding) {
    }
    void BindingSystem::rebuild() {
        struct Previous {
            bool mDone{};
            ControlIndex mSource{ NoControl };
            std::uint64_t mSourceIdentity{};
            bool mSeen{};
            std::vector<std::uint64_t> mRevisions{};
        };
        std::map<ControlIndex, std::vector<Previous>> previous;
        for (auto& slot : this->mSlots)
            if (this->mTree.alive(slot.mOwner) && this->mTree.node(slot.mOwner).mIdentity == slot.mIdentity)
                previous[slot.mOwner].push_back(
                    { slot.mDone, slot.mSource, slot.mSourceIdentity, slot.mSeen, std::move(slot.mRevisions) }
                );
        this->mSlots.clear();
        this->mObservers.clear();
        this->mOrder.clear();
        this->mInvalid = 0;
        this->mLimited = false;
        this->mGeneration = this->mTree.generation();
        this->mVisibility.resize(this->mTree.capacity());
        if (!this->mTree.alive(this->mTree.root())) return;
        struct Position {
            std::size_t mBegin{}, mEnd{}, mDepth{};
        };
        std::vector<Position> positions(this->mTree.capacity());
        std::map<std::string, std::vector<ControlIndex>, std::less<>> byName;
        std::map<Address, ControlIndex> scopes;
        std::vector<ControlIndex> stack{ this->mTree.root() };
        while (!stack.empty()) {
            auto id = stack.back();
            stack.pop_back();
            const auto& n = this->mTree.node(id);
            const auto position = this->mOrder.size();
            positions[id] = { position, position + 1, n.mParent == NoControl ? 0 : positions[n.mParent].mDepth + 1 };
            this->mOrder.push_back(id);
            byName[n.mName].push_back(id);
            stack.insert(stack.end(), n.mChildren.rbegin(), n.mChildren.rend());
        }
        for (auto it = this->mOrder.rbegin(); it != this->mOrder.rend(); ++it) {
            const auto parent = this->mTree.node(*it).mParent;
            if (parent != NoControl) positions[parent].mEnd = std::max(positions[parent].mEnd, positions[*it].mEnd);
        }
        const auto namedSource = [&](ControlIndex root, const std::string& name) {
            if (root == NoControl) return NoControl;
            auto [it, added] = scopes.try_emplace({ root, name }, NoControl);
            auto& found = it->second;
            const auto group = byName.find(name);
            if (!added || group == byName.end()) return found;
            const auto& bounds = positions[root];
            const auto start =
                std::ranges::lower_bound(group->second, bounds.mBegin, {}, [&](ControlIndex id) { return positions[id].mBegin; });
            for (auto i = start; i != group->second.end() && positions[*i].mBegin < bounds.mEnd; ++i)
                if (found == NoControl || positions[*i].mDepth < positions[found].mDepth) found = *i;
            return found;
        };
        std::size_t dependencies{};
        for (const auto owner : this->mOrder) {
            const auto& node = this->mTree.node(owner);
            std::size_t ordinal{};
            auto retain = [&](Slot slot) {
                if (dependencies + slot.mInputs.size() + 1 > DependencyLimit) {
                    this->mLimited = true;
                    return;
                }
                dependencies += slot.mInputs.size() + 1;
                slot.mOwner = owner;
                slot.mIdentity = node.mIdentity;
                auto old = previous.find(owner);
                if (old != previous.end() && ordinal < old->second.size()) {
                    auto& saved = old->second[ordinal];
                    slot.mDone = saved.mDone;
                    if (slot.mType == BindingType::View) {
                        slot.mSource = NoControl;
                        if (this->mTree.alive(saved.mSource)
                            && this->mTree.node(saved.mSource).mIdentity == saved.mSourceIdentity)
                            slot.mSource = saved.mSource;
                        slot.mSeen = saved.mSeen;
                        slot.mRevisions = std::move(saved.mRevisions);
                    }
                }
                if (this->mTree.alive(slot.mSource)) slot.mSourceIdentity = this->mTree.node(slot.mSource).mIdentity;
                ++ordinal;
                if (slot.mType == BindingType::View && slot.mSource != NoControl) {
                    for (const auto& input : slot.mInputs) {
                        this->mObservers[{ slot.mSource, input }].push_back(this->mSlots.size());
                        if (input.starts_with('#'))
                            this->mObservers[{ slot.mSource, input.substr(1) }].push_back(this->mSlots.size());
                    }
                }
                slot.mRevisions.resize(slot.mInputs.size());
                this->mSlots.push_back(std::move(slot));
            };
            if (!node.mBindings.isNull()) {
                const auto* entries = node.mBindings.array();
                this->mInvalid += entries ? entries->size() - node.mBindingSlots.size() : 1;
            }
            for (const auto& def : node.mBindingSlots) {
                const auto& record = def.mRecord;
                if (fieldFlag(record, "ignored")) continue;
                Slot slot;
                if (record.object()->contains("binding_type") && !record.get("binding_type").string()) ++this->mInvalid;
                if (def.mType == "none") continue;
                if (def.mType == "view")
                    slot.mType = BindingType::View;
                else if (def.mType == "collection_details")
                    slot.mType = BindingType::CollectionDetails;
                else if (def.mType == "collection")
                    slot.mType = BindingType::Collection;
                else
                    slot.mType = BindingType::Global;
                if (slot.mType == BindingType::View)
                    slot.mCondition = Condition::Always;
                else if (def.mCondition == "once")
                    slot.mCondition = Condition::Once;
                else if (def.mCondition == "always")
                    slot.mCondition = Condition::Always;
                else if (def.mCondition == "always_when_visible")
                    slot.mCondition = Condition::WhileVisible;
                else if (def.mCondition == "visible")
                    slot.mCondition = Condition::DirtyVisible;
                else if (def.mCondition == "visibility_changed")
                    slot.mCondition = Condition::VisibilityChanged;
                slot.mCollection = fieldText(record, "binding_collection_name");
                slot.mPrefix = fieldText(record, "binding_collection_prefix");
                const bool view = slot.mType == BindingType::View;
                const auto source = fieldText(record, view ? "source_property_name" : "binding_name");
                slot.mTarget = fieldText(record, view ? "target_property_name" : "binding_name_override");
                const auto name = fieldText(record, "source_control_name");
                const bool sibling = fieldFlag(record, "resolve_sibling_scope"),
                           ancestor = fieldFlag(record, "resolve_ancestor_scope");
                const bool collection = slot.mType == BindingType::Collection || slot.mType == BindingType::CollectionDetails;
                slot.mCollectionHash = collection && !slot.mCollection.empty() ? fnv1a32Hash(slot.mCollection) : 0;
                if (slot.mType == BindingType::CollectionDetails) {
                    const auto prefix = slot.mPrefix.empty() ? "#" : "#" + slot.mPrefix + "_";
                    auto metadata = [&](const std::string& key) {
                        slot.mDirect = key;
                        slot.mTarget = prefix + key;
                        slot.mRowMetadata = true;
                        retain(slot);
                    };
                    if (slot.mCollection.empty())
                        metadata("collections");
                    else {
                        metadata("collection_name");
                        metadata("collection_index");
                    }
                    continue;
                }
                if (view && sibling && ancestor) ++this->mInvalid;
                if (source.empty() || (view && slot.mTarget.empty()) || (collection && slot.mCollection.empty())) {
                    ++this->mInvalid;
                    continue;
                }
                if (view) {
                    if (name.empty())
                        slot.mSource = owner;
                    else if (ancestor && !sibling) {
                        for (auto id = owner; id != NoControl; id = this->mTree.node(id).mParent)
                            if (this->mTree.node(id).mName == name) {
                                slot.mSource = id;
                                break;
                            }
                    } else
                        slot.mSource = namedSource(sibling ? node.mParent : this->mTree.root(), name);
                }
                constexpr std::string_view Spaces{ " \t\r\n\v\f" };
                if (!view && source.starts_with('#') && source.find_first_of(Spaces) != source.npos) {
                    std::vector<std::string> words;
                    std::string_view rest{ source };
                    while (!rest.empty() && words.size() < 1024) {
                        const auto start = rest.find_first_not_of(Spaces);
                        if (start == rest.npos) {
                            rest = {};
                            break;
                        }
                        rest.remove_prefix(start);
                        const auto end = rest.find_first_of(Spaces);
                        const auto word = rest.substr(0, end);
                        if (!word.starts_with('#') || word.size() < 2) break;
                        words.emplace_back(word);
                        rest.remove_prefix(word.size());
                    }
                    if (!rest.empty() || words.empty()) {
                        ++this->mInvalid;
                        continue;
                    }
                    const auto overrideName = slot.mTarget;
                    for (const auto& word : words) {
                        slot.mDirect = word;
                        slot.mInputs = { word };
                        slot.mTarget = overrideName.empty() ? word : overrideName;
                        retain(slot);
                    }
                    continue;
                }
                if (source.starts_with('(')) {
                    auto compiled = node.mBindingExpressions.find(source);
                    if (compiled != node.mBindingExpressions.end())
                        slot.mProgram = compiled->second;
                    else {
                        auto p = ExprCompiler::compile(source, {});
                        if (p) slot.mProgram = std::make_shared<const ExprProgram>(std::move(*p));
                    }
                    if (!slot.mProgram || slot.mProgram->bindingNames().empty()) {
                        ++this->mInvalid;
                        continue;
                    }
                    const auto inputs = slot.mProgram->bindingSpellings();
                    slot.mInputs.assign(inputs.begin(), inputs.end());
                } else {
                    if (view && !source.starts_with('#')) continue;
                    slot.mDirect = source;
                    slot.mInputs.push_back(source);
                }
                if (slot.mTarget.empty()) slot.mTarget = source;
                retain(std::move(slot));
            }
            // An authored property whose value is an expression is a binding to the
            // controller, not a view onto the control that owns it. Vanilla screens
            // spell `"visible": "#shown"` with no `bindings` array, and that has to
            // ask the controller for `#shown` exactly like the equivalent explicit
            // record does. The property stays the target, so the answer is written
            // where the author put it, and the slot stays native so it writes the
            // property instead of a `#`-named bag field.
            for (const auto& [key, program] : node.mExpressions) {
                Slot slot;
                slot.mType = BindingType::Global;
                slot.mCondition = Condition::Always;
                slot.mSource = NoControl;
                slot.mTarget = key;
                slot.mNative = true;
                const auto inputs = program->bindingSpellings();
                slot.mInputs.assign(inputs.begin(), inputs.end());
                // A bare `#name` needs no evaluation: the controller's value is the
                // property value, so text, objects and arrays survive intact. A
                // compound expression is evaluated over the values fetched for its
                // inputs.
                if (!program->directBinding()) slot.mProgram = program;
                retain(std::move(slot));
            }
        }
    }
} // namespace perlin::ui::engine::json
