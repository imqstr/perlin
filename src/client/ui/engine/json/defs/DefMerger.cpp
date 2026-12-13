#include "client/ui/engine/json/defs/DefMerger.hpp"
#include "client/ui/engine/json/defs/DefModification.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        using Object = DefValue::Object;
        using Path = std::vector<std::string>;
        void overlay(Object& dst, const Object& src, std::optional<std::uint32_t> index, bool omitMods) {
            const bool atlas = index && (src.contains("uv") || src.contains("uv_size"));
            for (const auto& [name, value] : src) {
                if (omitMods && name == "modifications") continue;
                const auto key = atlas && name == "texture" ? "texture:" + std::to_string(*index) : name;
                auto& slot = dst[key];
                if (value.object()) {
                    auto nested = slot.object() ? *slot.object() : Object{};
                    overlay(nested, *value.object(), index, omitMods);
                    slot = DefValue(std::move(nested));
                } else
                    slot = value;
            }
        }
        template <class Edit>
        bool descend(DefValue& node, std::span<const std::string> rest, const Edit& edit) {
            if (rest.empty()) {
                edit(node);
                return true;
            }
            if (!node.object()) return false;
            const auto children = node.get("controls");
            if (!children.array()) return false;
            const auto& list = *children.array();
            for (std::size_t i{}; i < list.size(); ++i) {
                const auto* child = list[i].object();
                if (!child) continue;
                for (const auto& [key, value] : *child) {
                    if (detail::bareName(key) != detail::bareName(rest.front())) continue;
                    auto changed = value;
                    if (!descend(changed, rest.subspan(1), edit)) return false;
                    auto wrapper = *child;
                    wrapper[key] = std::move(changed);
                    auto newList = list;
                    newList[i] = DefValue(std::move(wrapper));
                    auto obj = *node.object();
                    obj["controls"] = DefValue(std::move(newList));
                    node = DefValue(std::move(obj));
                    return true;
                }
            }
            return false;
        }
        struct Pending {
            Path mPath;
            DefValue mEntries;
            std::string mKey;
        };
        using Names = std::map<std::string, std::string, std::less<>>;
        Path splitPath(std::string_view key, const Names& baseNames) {
            Path result;
            constexpr std::size_t MaxSegments{ 128 };
            while (true) {
                if (result.size() >= MaxSegments) return {};
                auto slash = key.find('/');
                result.emplace_back(key.substr(0, slash));
                if (slash == key.npos) break;
                key.remove_prefix(slash + 1);
            }
            const auto top = baseNames.find(detail::bareName(result.front()));
            if (top != baseNames.end())
                result.front() = top->second;
            else if (result.size() > 1)
                return {};
            return result;
        }
    } // namespace
    MergedFile
    DefMerger::merge(std::string_view path, std::span<const content::UiDocument> documents, const UiBehaviourSwitches&) {
        constexpr std::size_t MaxDepth{ 160 };
        MergedFile result;
        Object published;
        Names baseNames;
        bool initialized{};
        detail::MergeBudget budget;
        for (const auto& document : documents) {
            bool failed{};
            const auto dom = document.mJson.root();
            const auto report = [&](std::string_view key, DefIssue issue) {
                detail::ModContext{ failed, budget, result.mErrors, path, key, document.mPackIndex }.report(issue);
            };
            if (!dom.isObject()) {
                report({}, DefIssue::InvalidDocument);
                continue;
            }
            if (!initialized) {
                for (const auto& field : dom.lastMembers()) {
                    published.emplace(field.mKey, DefValue::read(field.mValue));
                    if (field.mValue.isObject()) baseNames.emplace(detail::bareName(field.mKey), field.mKey);
                }
                initialized = true;
                continue;
            }
            for (const auto& [name, field] : published)
                if (!budget.take(name.size() + 1)) break;
            if (budget.exceeded()) {
                report({}, DefIssue::Limit);
                break;
            }
            auto root = published;
            std::vector<Pending> pending;
            auto changes = dom.lastMembers();
            std::ranges::sort(changes, {}, [](const auto& entry) { return entry.mKey; });
            for (auto field : changes) {
                if (!field.mValue.isObject()) continue;
                auto parts = splitPath(field.mKey, baseNames);
                if (parts.empty()) {
                    report(field.mKey, DefIssue::PathMissing);
                    continue;
                }
                auto override = DefValue::read(field.mValue);
                if (!budget.take(root[parts.front()].cost()) || !budget.take(override.cost())) {
                    report(field.mKey, DefIssue::Limit);
                    break;
                }
                const auto edit = [&](DefValue& target) {
                    Object fields = target.object() ? *target.object() : Object{};
                    overlay(fields, *override.object(), document.mPackIndex, true);
                    target = DefValue(std::move(fields));
                };
                auto updated = root[parts.front()];
                if (!descend(updated, std::span(parts).subspan(1), edit)) {
                    report(field.mKey, DefIssue::PathMissing);
                    continue;
                }

                if (updated.depth() > MaxDepth) {
                    report(field.mKey, DefIssue::Limit);
                    continue;
                }
                root[parts.front()] = std::move(updated);
                auto mods = override.get("modifications");
                if (mods.array()) pending.push_back({ std::move(parts), std::move(mods), std::string(field.mKey) });
            }
            std::stable_sort(pending.begin(), pending.end(), [&](const Pending& a, const Pending& b) {
                if (a.mPath.size() != b.mPath.size()) return a.mPath.size() > b.mPath.size();
                return a.mKey < b.mKey;
            });
            for (const auto& mod : pending) {
                if (!budget.take(root[mod.mPath.front()].cost())) {
                    report(mod.mKey, DefIssue::Limit);
                    break;
                }
                const auto edit = [&](DefValue& node) {
                    Object fields = node.object() ? *node.object() : Object{};
                    detail::modify(
                        fields, *mod.mEntries.array(), { failed, budget, result.mErrors, path, mod.mKey, document.mPackIndex }
                    );
                    node = DefValue(std::move(fields));
                };
                auto updated = root[mod.mPath.front()];
                if (!descend(updated, std::span(mod.mPath).subspan(1), edit))
                    report(mod.mKey, DefIssue::PathMissing);
                else if (updated.depth() > MaxDepth)
                    report(mod.mKey, DefIssue::Limit);
                else if (!budget.exceeded())
                    root[mod.mPath.front()] = std::move(updated);
                if (budget.exceeded()) {
                    report(mod.mKey, DefIssue::Limit);
                    break;
                }
            }
            if (budget.exceeded()) break;
            if (!failed) published = std::move(root);
        }
        result.mRoot = DefValue(std::move(published));
        return result;
    }
    DefValue DefMerger::mergeGlobals(std::span<const content::UiDocument> documents) {
        Object globals;
        for (const auto& document : documents) {
            auto fields = DefValue::read(document.mJson.root());
            if (fields.object()) overlay(globals, *fields.object(), {}, false);
        }
        return DefValue(std::move(globals));
    }
} // namespace perlin::ui::engine::json
