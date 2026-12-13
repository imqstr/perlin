#include "client/ui/engine/json/defs/DefModification.hpp"
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json::detail {
    std::string_view bareName(std::string_view key) {
        return key.substr(0, key.find('@'));
    }
    void ModContext::report(DefIssue issue) const {
        this->mFailed = true;
        constexpr std::size_t MaxDiagnostics{ 4096 };
        if (this->mErrors.size() < MaxDiagnostics)
            this->mErrors.push_back({ issue, std::string(this->mPath), std::string(this->mKey), this->mPackIndex });
    }
    namespace {
        struct Item {
            DefValue mValue{};
            bool mSplice{}, mRemoved{};
        };
        using Items = std::list<Item>;
        struct ArrayEdit {
            Items mItems{};
            std::vector<std::pair<DefValue, Items::iterator>> mOriginal{};
        };
        bool matches(const DefValue& item, const DefValue& name, const DefValue& where) {
            if (const auto* s = name.string()) {
                const auto* o = item.object();
                return o && !o->empty() && bareName(o->begin()->first) == *s;
            }
            if (where.array()) return false;
            if (const auto* o = where.object()) {
                if (!item.object()) return false;
                const auto has = [&](const auto& field) {
                    const auto found = item.object()->find(field.first);
                    return found != item.object()->end() && found->second == field.second;
                };
                return std::ranges::any_of(*o, has);
            }
            return true;
        }
        bool known(std::string_view name) {
            constexpr std::string_view Operations[]{ "insert_front", "insert_back", "insert_before", "insert_after",
                                                     "move_front",   "move_back",   "move_before",   "move_after",
                                                     "remove",       "replace",     "swap" };
            return std::ranges::find(Operations, name) != std::end(Operations);
        }
        void apply(ArrayEdit& edit, const DefValue& entry, const ModContext& context) {
            auto& items = edit.mItems;
            auto op = entry.get("operation");
            if (!op.string()) {
                context.report(DefIssue::OperationMissing);
                return;
            }
            const auto& name = *op.string();
            if (!known(name)) {
                context.report(DefIssue::UnknownOperation);
                return;
            }
            auto value = entry.get("value");
            if ((name.starts_with("insert_") || name == "replace") && value.isNull()) {
                context.report(DefIssue::ValueMissing);
                return;
            }
            if (name == "insert_back") {
                items.push_back({ std::move(value), true });
                return;
            }
            if (name == "insert_front") {
                items.push_front({ std::move(value), true });
                return;
            }
            auto control = entry.get("control_name"), where = entry.get("where");
            if (!control.string() && !entry.object()->contains("where")) {
                context.report(DefIssue::SelectorMissing);
                return;
            }
            const auto locate = [&](const DefValue& key, const DefValue& match) {
                for (const auto& [original, it] : edit.mOriginal) {
                    if (!context.mBudget.take(original.cost()) || !context.mBudget.take(match.cost())) return items.end();
                    if (matches(original, key, match)) return it;
                }
                return items.end();
            };
            auto it = locate(control, where);
            if (it == items.end()) {
                if (control.string()) context.report(DefIssue::ControlMissing);
                return;
            }
            if (name == "remove") {
                it->mRemoved = true;
                return;
            }
            if (name == "replace") {
                *it = { std::move(value), true };
                return;
            }
            if (name.starts_with("insert_")) {
                items.insert(name == "insert_before" ? it : std::next(it), { std::move(value), true });
                return;
            }
            if (name == "move_front") {
                items.splice(items.begin(), items, it);
                return;
            }
            if (name == "move_back") {
                items.splice(items.end(), items, it);
                return;
            }
            auto targetName = entry.get("target_control");
            if (!targetName.string() && !entry.object()->contains("target")) {
                context.report(DefIssue::SelectorMissing);
                return;
            }
            auto target = locate(targetName, entry.get("target"));
            if (target == items.end()) {
                if (targetName.string()) context.report(DefIssue::ControlMissing);
                return;
            }
            if (target == it) return;
            if (name == "swap") {
                const auto after = std::next(target);
                if (after == it)
                    items.splice(target, items, it);
                else {
                    items.splice(it, items, target);
                    items.splice(after, items, it);
                }
            } else
                items.splice(name == "move_before" ? target : std::next(target), items, it);
        }
    } // namespace
    void modify(DefValue::Object& fields, const DefValue::Array& entries, const ModContext& context) {
        std::map<std::string, ArrayEdit, std::less<>> buffers;
        for (const auto& entry : entries) {
            if (!context.mBudget.take(entry.cost())) return;
            auto array = entry.get("array_name"), control = entry.get("control_name");
            if (!array.string() && !control.string()) {
                context.report(DefIssue::ArrayNameMissing);
                break;
            }
            const std::string key = array.string() ? *array.string() : "controls";
            auto [it, fresh] = buffers.try_emplace(key);
            if (fresh) {
                auto existing = fields.find(key);
                if (existing != fields.end() && !context.mBudget.take(existing->second.cost())) return;
                if (existing != fields.end() && existing->second.array())
                    for (const auto& v : *existing->second.array()) {
                        auto position = it->second.mItems.insert(it->second.mItems.end(), { v });
                        it->second.mOriginal.emplace_back(v, position);
                    }
            }
            apply(it->second, entry, context);
        }
        for (auto& [key, edit] : buffers) {
            auto& items = edit.mItems;
            const auto prior = fields.find(key);
            if (items.empty() && (prior == fields.end() || !prior->second.array())) continue;
            DefValue::Array values;
            for (auto& item : items) {
                if (item.mRemoved) continue;
                if (item.mSplice && item.mValue.array())
                    values.insert(values.end(), item.mValue.array()->begin(), item.mValue.array()->end());
                else
                    values.push_back(std::move(item.mValue));
            }
            fields[key] = DefValue(std::move(values));
        }
    }
} // namespace perlin::ui::engine::json::detail
