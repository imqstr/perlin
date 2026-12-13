#include "client/ui/engine/json/defs/DefSet.hpp"
#include <algorithm>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <utility>
#include <variant>

namespace perlin::ui::engine::json {
    namespace {
        struct Candidate {
            std::string mBase{};
            DefValue mFields{};
        };
        struct PendingDef {
            std::string mNamespace{};
            std::string mPath{};
            std::string mBase{};
            DefValue mFields{};
            std::vector<Candidate> mFill{};
        };
        std::optional<double> number(const DefValue& v) {
            if (const auto* n = std::get_if<double>(v.scalar())) return *n;
            if (const auto* i = std::get_if<std::int64_t>(v.scalar())) return static_cast<double>(*i);
            return {};
        }
    } // namespace
    const FlatDefinition* DefSet::find(std::string_view qualified) const {
        auto found = this->mDefinitions.find(qualified);
        return found == this->mDefinitions.end() ? nullptr : &found->second;
    }
    std::array<double, 4> DefSet::formatColor(std::string_view key) const {
        auto value = this->mGlobals.get(key);
        std::array<double, 4> white{ 1, 1, 1, 1 };
        if (!value.array() || value.array()->size() < 3) return white;
        auto result = white;
        for (std::size_t i{}; i < 3; ++i) {
            auto v = number((*value.array())[i]);
            if (!v) return white;
            result[i] = *v;
        }
        return result;
    }
    std::shared_ptr<const DefSet> DefSet::build(const content::UiDocumentSet& content, const UiBehaviourSwitches& switches) {
        constexpr std::size_t MaxErrors{ 4096 }, MaxDefinitions{ 131072 }, MaxChain{ 256 }, MaxFields{ 4U << 20 };
        auto out = std::make_shared<DefSet>();
        const auto report = [&](DefIssue issue, std::string_view path, std::string_view key) {
            if (out->mErrors.size() < MaxErrors) out->mErrors.push_back({ issue, std::string(path), std::string(key), 0 });
        };
        for (const auto& error : content.mErrors) {
            if (out->mErrors.size() >= MaxErrors) break;
            if (error.mIssue == content::ContentIssue::InvalidJson || error.mIssue == content::ContentIssue::Limit)
                out->mErrors.push_back(
                    { error.mIssue == content::ContentIssue::Limit ? DefIssue::Limit : DefIssue::InvalidDocument,
                      error.mPath,
                      {},
                      error.mPackIndex }
                );
        }
        out->mGlobals = DefMerger::mergeGlobals(content.globals());
        std::map<std::string, PendingDef, std::less<>> pending;
        std::size_t duplicateWork{};
        auto paths = content.mUiDefs;
        std::ranges::sort(paths);
        paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
        if (switches.mLaterDefinitionWins) std::ranges::reverse(paths);
        for (const auto& path : paths) {
            const auto files = content.mByPath.find(path);
            if (files == content.mByPath.end()) {
                report(DefIssue::InvalidDocument, path, {});
                continue;
            }
            auto file = DefMerger::merge(path, files->second, switches);
            ++out->mMergedFiles;
            for (auto& error : file.mErrors)
                if (out->mErrors.size() < MaxErrors) out->mErrors.push_back(std::move(error));
            auto ns = file.mRoot.get("namespace");
            const std::string space = ns.string() ? *ns.string() : "_root";
            out->mNamespaces.insert(space);
            const auto& members = *file.mRoot.object();
            for (auto it = members.rbegin(); it != members.rend(); ++it) {
                const auto& [key, body] = *it;
                if (!body.object()) continue;
                constexpr std::size_t MaxNameBytes{ 1024 };
                if (space.size() > MaxNameBytes || key.size() > MaxNameBytes || pending.size() >= MaxDefinitions) {
                    report(DefIssue::Limit, path, key);
                    break;
                }
                const auto at = key.find('@');
                std::string base;
                if (at != key.npos) {
                    base = key.substr(at + 1);
                    if (base.find('.') == base.npos) base = space + "." + base;
                }
                const auto name = space + "." + key.substr(0, at);
                auto [winner, inserted] = pending.try_emplace(name, PendingDef{ space, path, base, body });
                if (!inserted && winner->second.mBase == name) {
                    auto& first = winner->second;
                    const auto cost = body.object()->size() + first.mFields.object()->size();
                    if (cost > MaxFields - duplicateWork) {
                        report(DefIssue::Limit, path, name);
                        first.mBase = name;
                        break;
                    }
                    duplicateWork += cost;
                    auto merged = *body.object();
                    for (const auto& [field, value] : *first.mFields.object())
                        if (!value.isNull()) merged[field] = value;
                    first.mFields = DefValue(std::move(merged));
                    first.mBase = std::move(base);
                } else if (!inserted) {
                    if (duplicateWork >= MaxFields) {
                        report(DefIssue::Limit, path, name);
                        break;
                    }
                    ++duplicateWork;
                    winner->second.mFill.push_back({ std::move(base), body });
                }
            }
        }
        struct Work {
            std::string mName{};
            std::size_t mDepth{ 1 };
            std::optional<DefIssue> mFailure{};
        };
        std::deque<Work> ready;
        std::map<std::string, std::vector<std::string>, std::less<>> children;
        for (const auto& [name, entry] : pending) {
            if (entry.mBase.empty())
                ready.push_back({ name, 1, {} });
            else if (!pending.contains(entry.mBase))
                ready.push_back({ name, 1, DefIssue::MissingBase });
            else
                children[entry.mBase].push_back(name);
        }
        std::size_t retained{}, retainedKeyBytes{};
        constexpr std::size_t MaxRetainedKeyBytes{ 32U << 20 };
        while (!ready.empty()) {
            auto work = std::move(ready.front());
            ready.pop_front();
            const auto& raw = pending.at(work.mName);
            const auto* parent = out->find(raw.mBase);
            const auto own = raw.mFields.object()->size();
            const auto inherited = parent ? parent->mFields.object()->size() : 0;
            if (!work.mFailure && (work.mDepth > MaxChain || own + inherited > MaxFields - retained))
                work.mFailure = DefIssue::Limit;
            if (!work.mFailure) {
                DefValue::Object fields = parent ? *parent->mFields.object() : DefValue::Object{};
                for (const auto& [key, value] : *raw.mFields.object())
                    if (!value.isNull()) fields[key] = value;
                if (!raw.mFill.empty()) {
                    std::vector<Candidate> sources(raw.mFill.rbegin(), raw.mFill.rend());
                    std::set<const DefValue::Object*> seen{ raw.mFields.object() };
                    while (!sources.empty()) {
                        auto candidate = std::move(sources.back());
                        sources.pop_back();
                        const auto* source = candidate.mFields.object();
                        if (!source || !seen.insert(source).second) continue;
                        const auto cost = source->size() + 1;
                        if (cost > MaxFields - duplicateWork) {
                            work.mFailure = DefIssue::Limit;
                            break;
                        }
                        duplicateWork += cost;
                        for (const auto& [key, value] : *source)
                            if (!value.isNull()) fields.try_emplace(key, value);
                        const auto next = pending.find(candidate.mBase);
                        if (next == pending.end() || seen.contains(next->second.mFields.object())) continue;
                        const auto& inheritedCandidate = next->second;
                        if (inheritedCandidate.mFill.size() > MaxFields - duplicateWork) {
                            work.mFailure = DefIssue::Limit;
                            break;
                        }
                        duplicateWork += inheritedCandidate.mFill.size();
                        sources.insert(sources.end(), inheritedCandidate.mFill.rbegin(), inheritedCandidate.mFill.rend());
                        sources.push_back({ inheritedCandidate.mBase, inheritedCandidate.mFields });
                    }
                }
                std::size_t bytes{};
                for (const auto& field : fields)
                    bytes += field.first.size();
                if (work.mFailure || fields.size() > MaxFields - retained || bytes > MaxRetainedKeyBytes - retainedKeyBytes)
                    work.mFailure = DefIssue::Limit;
                else {
                    retained += fields.size();
                    retainedKeyBytes += bytes;
                    out->mDefinitions.emplace(
                        work.mName, FlatDefinition{ raw.mNamespace, raw.mPath, raw.mNamespace, DefValue(std::move(fields)) }
                    );
                }
            }
            if (work.mFailure) {
                report(*work.mFailure, raw.mPath, work.mName);
                out->mUnavailable[work.mName] = *work.mFailure;
            }
            const auto deps = children.find(work.mName);
            if (deps != children.end())
                for (const auto& name : deps->second)
                    ready.push_back({ name, work.mDepth + 1, work.mFailure });
        }
        for (const auto& [name, entry] : pending) {
            if (out->find(name) || out->mUnavailable.contains(name)) continue;
            report(DefIssue::Cycle, entry.mPath, name);
            out->mUnavailable[name] = DefIssue::Cycle;
        }
        out->mControls.add(out->mGlobals);
        for (const auto& entry : out->mDefinitions)
            out->mControls.add(entry.second.mFields);
        if (out->mControls.limited()) report(DefIssue::Limit, {}, {});
        return out;
    }
} // namespace perlin::ui::engine::json
