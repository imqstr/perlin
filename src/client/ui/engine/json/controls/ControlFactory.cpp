#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        void inheritBag(DefValue::Object& child, const DefValue::Object& parent) {
            for (const auto& [key, value] : parent) {
                auto [it, inserted] = child.try_emplace(key, value);
                if (!inserted && it->second.isNull()) it->second = value;
            }
        }
        class KeyWriter {
        public:
            static constexpr std::size_t MaxBytes{ 64U << 10 };
            bool append(std::string_view text) {
                if (text.size() > MaxBytes - this->mText.size()) return false;
                this->mText.append(text);
                return true;
            }
            bool value(const DefValue& v, bool json, unsigned depth = 0) {
                if (depth > 128) return false;
                if (const auto* text = v.string()) return depth ? this->quoted(*text) : this->append(*text);
                if (const auto* b = std::get_if<bool>(v.scalar())) return this->append(*b ? "true" : "false");
                if (const auto* i = std::get_if<std::int64_t>(v.scalar())) return this->append(std::to_string(*i));
                if (const auto* d = std::get_if<double>(v.scalar())) {
                    if (depth && !std::isfinite(*d)) return this->append("null");
                    char buf[64];
                    auto [end, ec] = std::to_chars(buf, buf + sizeof(buf), *d);
                    return ec == std::errc{} && this->append({ buf, static_cast<std::size_t>(end - buf) });
                }
                if (v.isNull()) return this->append("null");
                if (!json) return true;
                if (const auto* list = v.array()) {
                    if (!this->append("[")) return false;
                    for (std::size_t i{}; i < list->size(); ++i)
                        if ((i && !this->append(",")) || !this->value((*list)[i], true, depth + 1)) return false;
                    return this->append("]");
                }
                if (!this->append("{")) return false;
                bool first = true;
                for (const auto& [name, entry] : *v.object()) {
                    if ((!first && !this->append(",")) || !this->quoted(name) || !this->append(":")
                        || !this->value(entry, true, depth + 1))
                        return false;
                    first = false;
                }
                return this->append("}");
            }
            std::string take() {
                return std::move(this->mText);
            }

        private:
            bool quoted(std::string_view text) {
                constexpr std::string_view Hex{ "0123456789abcdef" };
                if (!this->append("\"")) return false;
                for (char c : text) {
                    auto byte = static_cast<unsigned char>(c);
                    if (byte < 32) {
                        const char code[]{ '\\', 'u', '0', '0', Hex[byte >> 4], Hex[byte & 15] };
                        if (!this->append({ code, sizeof(code) })) return false;
                    } else {
                        if ((c == '"' || c == '\\') && !this->append("\\")) return false;
                        if (!this->append({ &c, 1 })) return false;
                    }
                }
                return this->append("\"");
            }
            std::string mText{};
        };
    } // namespace
    ControlIndex ControlTree::appendNode(Work& work, ControlNode n) {
        ControlIndex index;
        if (this->mFree.empty()) {
            index = static_cast<ControlIndex>(this->mNodes.size());
            this->mNodes.push_back(std::move(n));
        } else {
            index = this->mFree.back();
            this->mFree.pop_back();
            this->mNodes[index] = std::move(n);
        }
        work.mCreated.push_back(index);
        return index;
    }
    ControlIndex ControlTree::create(
        Work& work, ControlIndex parent, std::string_view ns, std::string key, const DefValue& body, const DefVariables& frame,
        const DefValue::Object& inherited, const Item& item
    ) {
        constexpr std::size_t MaxNodes{ 32768 }, MaxDepth{ 96 }, MaxWork{ 32U << 20 };
        if (work.mFailed) return NoControl;
        auto fail = [&](DefIssue issue, std::string_view detail) {
            this->diagnostic(issue, key, detail);
            ++this->mDropped;
        };
        const auto depth = work.mPath.size();
        if (depth >= MaxDepth || work.mCreated.size() >= MaxNodes || (this->mFree.empty() && this->mNodes.size() >= MaxNodes)
            || frame.size() + inherited.size() + 1 > MaxWork - work.mCost) {
            fail(DefIssue::Limit, "tree expansion");
            work.mFailed = true;
            return NoControl;
        }
        work.mCost += frame.size() + inherited.size() + 1;
        DefResolver resolver{ *this->mDefinitions, this->mSwitches };
        if (key.contains('$')) {
            KeyWriter expanded;
            for (std::size_t pos = 0; pos < key.size();) {
                if (key.size() > KeyWriter::MaxBytes || work.mPath.size() + 1 > MaxWork - work.mCost) {
                    fail(DefIssue::Limit, "child name");
                    work.mFailed = true;
                    return NoControl;
                }
                work.mCost += work.mPath.size() + 1;
                auto token = key.find('$', pos);
                if (!expanded.append(std::string_view(key).substr(pos, token == key.npos ? key.npos : token - pos))) {
                    fail(DefIssue::Limit, "child name");
                    work.mFailed = true;
                    return NoControl;
                }
                if (token == key.npos) break;
                auto end = key.find_first_of("@$", token + 1);
                auto var = key.substr(token, end == key.npos ? key.npos : end - token);
                auto lookup = [&](const std::string& search, bool exact) -> const DefValue* {
                    auto read = [&](const DefVariables& scope) -> const DefValue* {
                        auto it = scope.find(search);
                        if (it == scope.end() || (exact ? !it->second.string() : it->second.isNull())) return nullptr;
                        return &it->second;
                    };
                    if (auto v = read(frame)) return v;
                    for (auto it = work.mPath.rbegin(); it != work.mPath.rend(); ++it)
                        if (it->mFrame)
                            if (auto v = read(*it->mFrame)) return v;
                    return read(this->mGlobals);
                };
                const auto* value = lookup(var, true);
                if (!value) value = lookup(var + "|default", false);
                if (value && (value->cost() > KeyWriter::MaxBytes || value->cost() > MaxWork - work.mCost)) {
                    fail(DefIssue::Limit, "child name");
                    work.mFailed = true;
                    return NoControl;
                }
                if (value) work.mCost += value->cost();
                if (!(value ? expanded.value(*value, this->mSwitches.mCompoundTemplateDefaultUsesJson) : expanded.append(var))) {
                    fail(DefIssue::Limit, "child name");
                    work.mFailed = true;
                    return NoControl;
                }
                if (end == key.npos) break;
                pos = end;
            }
            key = expanded.take();
        }
        auto at = key.find('@');
        auto name = key.substr(0, at);
        if (at != key.npos) {
            auto ref = key.substr(at + 1);
            if (name.empty()) {
                auto pos = ref.rfind('.');
                name = ref.substr(pos == ref.npos ? 0 : pos + 1);
            }
        } else if (parent == NoControl) {
            auto pos = name.rfind('.');
            if (pos != name.npos) name.erase(0, pos + 1);
        }
        PropertyBag context;
        context.mCollectionName = item.mCollection;
        context.mCollectionIndex = item.mIndex;
        for (const auto& [k, v] : inherited)
            if (v.scalar()) context.mValues[fnv1a32Hash(k)] = *v.scalar();
        auto control = resolver.resolve(ns, key, body, frame, context);
        std::size_t scopeIndex{};
        for (auto issue : control.mIssues) {
            if (scopeIndex < control.mScopeIssues.size() && control.mScopeIssues[scopeIndex].first == issue) {
                this->diagnostic(issue, key, control.mScopeIssues[scopeIndex++].second);
            } else if (issue == DefIssue::MissingBase || issue == DefIssue::Cycle) {
                auto ref = at == key.npos ? key : key.substr(key.find('@') + 1);
                if (ref.find('.') == ref.npos) ref = std::string(ns) + "." + ref;
                this->diagnostic(issue, key, ref);
            } else if (issue == DefIssue::UnknownType) {
                auto type = resolver.property(control, "type");
                DefValue missing;
                if (at != key.npos) {
                    auto ref = key.substr(at + 1);
                    if (!ref.contains('.')) ref = std::string(ns) + "." + ref;
                    if (!this->mDefinitions->find(ref)) missing = DefValue(UiValue(std::move(ref)));
                }
                this->diagnostic(issue, key, type.string() ? *type.string() : "", missing);
            } else
                this->diagnostic(issue, key);
        }
        if (control.mIgnored) {
            ++this->mIgnored;
            return NoControl;
        }
        ControlNode n;
        n.mIdentity = ++this->mNextIdentity;
        n.mType = controlType(control.mType);
        n.mParent = parent;
        n.mName = name;
        n.mNamespace = std::string(ns);
        n.mInheritsCollectionIndex = parent != NoControl && !item.mDynamic;
        n.mInheritsCollectionName = n.mInheritsCollectionIndex;
        n.mCollectionIndex = item.mIndex;
        n.mCollectionName = item.mCollection;
        if (at != key.npos) {
            auto ref = key.substr(key.find('@') + 1);
            if (auto dot = ref.rfind('.'); dot != ref.npos) n.mNamespace = ref.substr(0, dot);
        }
        if (!control.active()) {
            if (std::ranges::find(control.mIssues, DefIssue::UnknownType) != control.mIssues.end())
                return this->appendNode(work, std::move(n));
            ++this->mDropped;
            return NoControl;
        }
        const auto* own = this->mDefinitions->controls().find(control.mInstance);
        const auto* base = this->mDefinitions->controls().find(control.mDefinition);
        const bool ownsChildren = !control.mInstance.get("controls").isNull();
        const auto* children = ownsChildren ? own : base;
        ControlDef expandedChildren;
        auto rawChildren = ownsChildren ? control.mInstance.get("controls") : control.mDefinition.get("controls");
        if ((!children || !rawChildren.array()) && !rawChildren.isNull()) {
            std::vector<DefIssue> issues;
            std::vector<std::pair<DefIssue, std::string>> scopeIssues;
            auto resolved = resolver.property(control, "controls", &issues, &scopeIssues);
            if (resolved.array() || resolved.object()) {
                expandedChildren = compileControl(DefValue(
                    DefValue::Object{
                        { "controls", resolved }
                }
                ));
                children = &expandedChildren;
            } else {
                children = nullptr;
                if (!issues.empty()) ++this->mUnexpandedChildLists;
                std::size_t next{};
                for (auto issue : issues) {
                    const auto named = next < scopeIssues.size() && scopeIssues[next].first == issue;
                    this->diagnostic(issue, key, named ? scopeIssues[next++].second : "controls");
                    if (issue == DefIssue::Limit) work.mFailed = true;
                }
            }
        }
        auto origin = ownsChildren || !base ? control.mInstance.object() : control.mDefinition.object();
        if (std::ranges::any_of(work.mPath, [&](const Visit& v) {
                return v.mDefinition == origin && v.mInstance == body.object() && v.mFrame && *v.mFrame == control.mVariables;
            })) {
            fail(DefIssue::Cycle, "recursive controls");
            return NoControl;
        }
        auto shadowed = work.mPath.empty() ? nullptr : work.mPath.back().mShadowedKeyStrings;
        if (!control.mShadowedStrings.empty()) {
            const auto cost = (shadowed ? shadowed->size() : 0) + control.mShadowedStrings.size();
            if (cost > MaxWork - work.mCost) {
                fail(DefIssue::Limit, "deferred child-name scope");
                work.mFailed = true;
                return NoControl;
            }
            work.mCost += cost;
            if (shadowed) {
                auto merged = std::make_shared<DefVariables>(*shadowed);
                for (auto& [key, prior] : control.mShadowedStrings)
                    (*merged)[key] = std::move(prior);
                shadowed = std::move(merged);
            } else {
                shadowed = std::make_shared<const DefVariables>(std::move(control.mShadowedStrings));
            }
        }
        work.mPath.push_back({ origin, body.object(), &control.mVariables, shadowed });
        const auto descendants = [&](ControlIndex target, const DefValue::Object& bag, const Item& childItem) {
            if (!children) return;
            for (const auto& [child, props] : children->mChildren) {
                if (work.mFailed) break;
                const auto index =
                    this->create(work, target, control.mControlsNamespace, child, props, control.mVariables, bag, childItem);
                if (index != NoControl) this->node(target).mChildren.push_back(index);
            }
        };
        this->specialize(n, control, base, own, work);
        if (work.mFailed) {
            fail(DefIssue::Limit, "property expansion");
            work.mPath.pop_back();
            return NoControl;
        }
        const auto get = [&](std::string_view keyName) {
            auto it = n.mProperties.find(keyName);
            return it == n.mProperties.end() ? DefValue{} : it->second;
        };
        auto bag = get("property_bag");
        if (bag.object()) n.mBag = *bag.object();
        inheritBag(n.mBag, inherited);
        bag = get("property_bag_for_children");
        if (bag.object()) n.mChildBag = *bag.object();
        inheritBag(n.mChildBag, inherited);
        n.mBindings = get("bindings");
        n.mDefinition = base;
        n.mInstance = own;
        const auto* bindingSource = control.mInstance.get("bindings").isNull() ? base : own;
        n.mBindingSlots = bindingSource && bindingSource->mBindings == n.mBindings ? bindingSource->mBindingSlots
                                                                                   : compileBindingSlots(n.mBindings);
        if (!item.mDynamic && this->alive(parent)
            && this->node(parent).mComponents.test(static_cast<std::size_t>(ComponentKind::Grid))) {
            const auto position = get("grid_position"), dimensions = this->property(parent, "grid_dimensions");
            if (position.array() && position.array()->size() == 2 && dimensions.array() && dimensions.array()->size() == 2) {
                const auto* x = std::get_if<std::int64_t>((*position.array())[0].scalar());
                const auto* y = std::get_if<std::int64_t>((*position.array())[1].scalar());
                const auto* columns = std::get_if<std::int64_t>((*dimensions.array())[0].scalar());
                if (x && y && columns && *x >= 0 && *y >= 0 && *columns > 0 && *x <= std::numeric_limits<std::int32_t>::max()
                    && *y <= (std::numeric_limits<std::int32_t>::max() - *x) / *columns) {
                    n.mInheritsCollectionIndex = false;
                    n.mCollectionIndex = static_cast<std::int32_t>(*y * *columns + *x);
                }
            }
        }
        const auto indexValue = get("collection_index");
        if (const auto* i = std::get_if<std::int64_t>(indexValue.scalar());
            i && *i >= 0 && *i <= std::numeric_limits<std::int32_t>::max()) {
            n.mInheritsCollectionIndex = false;
            n.mCollectionIndex = static_cast<std::int32_t>(*i);
        }
        if (auto collection = get("collection_name"); collection.string()) {
            n.mInheritsCollectionName = false;
            n.mCollectionName = *collection.string();
        }
        n.refreshBase();
        n.mComponents = componentMask(n.mType, DefValue(n.mProperties));
        const auto index = this->appendNode(work, std::move(n));
        auto& node = this->node(index);
        refreshComponents(this->mTables, index, node.mComponents, node.mProperties);
        this->prepareExpansion(index, control);
        if (auto host = this->mExpansion.find(index); host != this->mExpansion.end() && !host->second.mFactory)
            host->second.mShadowedKeyStrings = std::move(shadowed);
        const auto childBag = node.mChildBag;
        const Item childItem{ node.mCollectionName, node.mCollectionIndex };
        descendants(index, childBag, childItem);
        if (!work.mFailed) this->initializeGrid(work, index);
        work.mPath.pop_back();
        return index;
    }
} // namespace perlin::ui::engine::json
