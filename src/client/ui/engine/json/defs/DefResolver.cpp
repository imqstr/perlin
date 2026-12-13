#include "client/ui/engine/json/defs/DefResolver.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include "client/ui/engine/json/expr/ExprLimits.hpp"
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        DefValue first(const ResolvedControl& control, std::string_view key) {
            auto v = control.mInstance.get(key);
            return v.isNull() ? control.mDefinition.get(key) : v;
        }
        bool boolean(const DefValue& value) {
            const auto* b = std::get_if<bool>(value.scalar());
            return b && *b;
        }
        constexpr std::size_t MaxEvaluationDiagnostics{ 4096 };
        struct EvaluationBudget {
            std::size_t mRemaining{ 4U << 20 };
            bool mExceeded{};
            bool take(std::size_t amount) {
                if (this->mExceeded || amount > this->mRemaining) {
                    this->mExceeded = true;
                    return false;
                }
                this->mRemaining -= amount;
                return true;
            }
        };
        struct Evaluation {
            const DefVariables& mVariables;
            const UiBehaviourSwitches& mSwitches;
            const PropertyBag* mBag{};
            EvaluationBudget& mBudget;
            DefExpressionMemo& mMemo;
            std::vector<DefIssue>* mIssues{};
            std::vector<std::pair<DefIssue, std::string>>* mScopeIssues{};
            struct Read {
                DefValue mValue{};
                bool mReady{ true };
                bool mReadsBag{};
            };
            std::set<std::string_view> mActive{};
            std::map<std::string_view, Read> mCached{};
            void report(DefIssue issue, std::string_view name = {}) const {
                if (this->mScopeIssues && !name.empty() && this->mScopeIssues->size() < MaxEvaluationDiagnostics)
                    this->mScopeIssues->emplace_back(issue, name);
                if (this->mIssues && this->mIssues->size() < MaxEvaluationDiagnostics) this->mIssues->push_back(issue);
            }
            Read variable(std::string_view name) {
                if (!this->mBudget.take(name.size() + 1)) return { {}, false };
                auto it = this->mVariables.find(name);
                if (it == this->mVariables.end()) it = this->mVariables.find(std::string(name) + "|default");
                if (it == this->mVariables.end()) {
                    this->report(DefIssue::MissingVariable, name);
                    return { {}, false };
                }
                const auto key = std::string_view(it->first);
                if (auto memo = this->mCached.find(key); memo != this->mCached.end()) return memo->second;
                constexpr std::size_t MaxAliases{ 128 };
                if (this->mActive.size() >= MaxAliases) {
                    this->report(DefIssue::Limit);
                    return { {}, false };
                }
                if (!this->mActive.insert(key).second) {
                    this->report(DefIssue::Cycle, key);
                    return { {}, false };
                }
                auto result = this->read(it->second);
                this->mActive.erase(key);
                this->mCached.emplace(key, result);
                return result;
            }
            Read read(DefValue value) {
                if (!this->mBudget.take(1)) return { {}, false };
                while (boolean(value.get("__string"))) {
                    const bool raw = boolean(value.get("__rawtext"));
                    value = value.get("value");
                    if (raw) return { value.literalText() };
                    if (!this->mBudget.take(1)) return { {}, false };
                }
                const auto* text = value.string();
                if (!text || value.isLiteralText()) return { value };
                if (!this->mBudget.take(text->size())) return { {}, false };
                if (text->starts_with('$')) return this->variable(*text);
                const bool binding = text->starts_with('#');
                if (binding && !this->mBag) return { value, false };
                if (!binding && !text->starts_with('(')) return { value };
                if (!binding) {
                    if (const auto* result = this->mMemo.find(*text, this->mBag != nullptr))
                        return { result->mValue, true, result->mReadsBag };
                }
                bool readsBag = binding;
                const auto program = ExprCompiler::compileWithLookup(
                    *text, [this, &readsBag](std::string_view name) -> std::expected<UiValue, ExprError> {
                        auto slot = this->variable(name);
                        readsBag |= slot.mReadsBag;
                        if (!slot.mReady || !slot.mValue.scalar()) return std::unexpected(ExprError::MissingVariable);
                        if (slot.mValue.cost() > ExprLimits::ValueBytes + 1 || !this->mBudget.take(slot.mValue.cost()))
                            return std::unexpected(ExprError::Limit);
                        return *slot.mValue.scalar();
                    }
                );
                if (!program) {
                    if (program.error() == ExprError::Limit) this->report(DefIssue::Limit);
                    return { value, false };
                }
                if (!this->mBag && !program->bindingNames().empty()) return { value, false };
                const PropertyBag empty;
                auto result = program->evaluate(this->mBag ? *this->mBag : empty, this->mSwitches);
                if (!result) {
                    if (result.error() == ExprError::Limit) this->report(DefIssue::Limit);
                    return { value, false };
                }
                if (const auto* str = std::get_if<std::string>(&*result); str && !this->mBudget.take(str->size()))
                    return { {}, false };
                auto typed = DefValue(std::move(*result)).literalText();
                readsBag |= !program->bindingNames().empty();
                if (!binding) this->mMemo.remember(*text, typed, readsBag);
                return { std::move(typed), true, readsBag };
            }
        };
        DefValue evaluate(
            DefValue v, const DefVariables& vars, const UiBehaviourSwitches& switches, const PropertyBag* bag,
            EvaluationBudget& budget, DefExpressionMemo& memo, std::vector<DefIssue>* issues,
            std::vector<std::pair<DefIssue, std::string>>* scopes
        ) {
            Evaluation evaluation{ vars, switches, bag, budget, memo, issues, scopes };
            return evaluation.read(std::move(v)).mValue;
        }
        bool requiresTrue(const DefValue& v) {
            if (const auto* b = std::get_if<bool>(v.scalar())) return *b;
            if (const auto* i = std::get_if<std::int64_t>(v.scalar())) return *i != 0;
            if (const auto* d = std::get_if<double>(v.scalar())) return *d != 0;
            if (v.string()) return !v.string()->empty();
            if (v.array()) return !v.array()->empty();
            return v.object() && !v.object()->empty();
        }
        DefVariables localDeclarations(const DefVariables& parent, const DefValue& definition, const DefValue& instance) {
            DefVariables locals;
            for (const auto* layer : { &definition, &instance }) {
                if (!layer->object()) continue;
                for (const auto& [key, value] : *layer->object())
                    if (key.starts_with('$') && !value.isNull()) locals[key] = value;
            }
            for (auto& [key, value] : locals) {
                if (value.isLiteralText() || !value.string() || *value.string() != key) continue;
                if (const auto real = parent.find(key); real != parent.end())
                    value = real->second;
                else if (const auto localDefault = locals.find(key + "|default"); localDefault != locals.end())
                    value = localDefault->second;
                else if (const auto parentDefault = parent.find(key + "|default"); parentDefault != parent.end())
                    value = parentDefault->second;
            }
            return locals;
        }
        DefValue texture(const ResolvedControl& control) {
            std::uint32_t highest{};
            DefValue result = first(control, "texture");
            for (const auto* layer : { &control.mDefinition, &control.mInstance }) {
                if (!layer->object()) continue;
                for (const auto& [key, value] : *layer->object()) {
                    constexpr std::string_view Prefix{ "texture:" };
                    const auto prefix = key.find(Prefix);
                    if (prefix == key.npos || value.isNull()) continue;
                    std::uint32_t n{};
                    const auto end = key.data() + key.size();
                    const auto [ptr, ec] = std::from_chars(key.data() + prefix + Prefix.size(), end, n);
                    if (ec == std::errc{} && ptr == end && n > 0 && n >= highest) {
                        result = value;
                        highest = n;
                    }
                }
            }
            return result;
        }
    } // namespace
    const DefExpressionMemo::Result* DefExpressionMemo::find(std::string_view text, bool hasBag) const {
        const auto entry = this->mEntries.find(text);
        if (entry == this->mEntries.end() || (entry->second.mReadsBag && !hasBag)) return nullptr;
        return &entry->second;
    }
    void DefExpressionMemo::remember(std::string_view text, DefValue value, bool readsBag) {
        constexpr std::size_t MaxEntries{ 4096 };
        constexpr std::size_t MaxBytes{ 1U << 20 };
        const auto bytes = sizeof(Result) + text.size() + value.cost();
        if (this->mEntries.size() >= MaxEntries || bytes > MaxBytes - this->mBytes) return;
        if (this->mEntries.try_emplace(std::string(text), Result{ std::move(value), readsBag }).second) this->mBytes += bytes;
    }
    bool ResolvedControl::active() const {
        return !this->mIgnored && !this->mType.empty();
    }
    DefResolver::DefResolver(const DefSet& definitions, UiBehaviourSwitches switches)
        : mDefinitions{ definitions }, mSwitches{ switches } {
    }
    DefVariables DefResolver::globals(const UiGlobalVariables& native, const UiVariableScope& screen) const {
        DefVariables vars = *this->mDefinitions.globals().object();
        vars["$use_normalized_font_size"] = DefValue(UiValue(false));
        for (const auto& [key, value] : native.mValues)
            vars[key] = DefValue(value);
        for (const auto& [key, pair] : native.mSizes)
            vars[key] = DefValue(DefValue::Array{ DefValue(pair[0]), DefValue(pair[1]) });
        for (const auto& [key, value] : screen)
            vars[key] = DefValue(value);
        return vars;
    }
    ResolvedControl DefResolver::resolve(
        std::string_view nameSpace, std::string_view key, const DefValue& instance, const DefVariables& parent,
        const PropertyBag& bag
    ) const {
        ResolvedControl out;
        out.mInstance = instance;
        out.mControlsNamespace = nameSpace;
        EvaluationBudget budget;
        constexpr std::size_t MaxVariables{ 8192 };
        if (parent.size() > MaxVariables) {
            out.mIssues.push_back(DefIssue::Limit);
            return out;
        }
        out.mVariables = parent;
        const auto at = key.find('@');
        const auto ref = at == key.npos ? key : key.substr(at + 1);
        const auto qualified = ref.find('.') == ref.npos ? std::string(nameSpace) + "." + std::string(ref) : std::string(ref);
        const auto* def = this->mDefinitions.find(qualified);
        if (def && (at != key.npos || instance.isNull())) {
            out.mDefinition = def->mFields;
            out.mControlsNamespace = def->mNamespace;
        } else if (at != key.npos || instance.isNull()) {
            const auto& failures = this->mDefinitions.unavailable();
            const auto issue = failures.find(qualified);
            const auto dot = qualified.rfind('.');
            const auto scope = std::string_view(qualified).substr(0, dot);
            if (issue != failures.end() || this->mDefinitions.hasNamespace(scope))
                out.mIssues.push_back(issue == failures.end() ? DefIssue::MissingBase : issue->second);
            if (instance.isNull()) return out;
            out.mControlsNamespace = scope;
        }
        const auto locals = localDeclarations(parent, out.mDefinition, out.mInstance);
        for (const auto& [key, value] : locals)
            out.mVariables[key] = value;
        if (out.mVariables.size() > MaxVariables) {
            out.mIssues.push_back(DefIssue::Limit);
            return out;
        }
        const auto assign = [&](const std::string& k, const DefValue& v, DefValue evaluated) {
            auto& value = out.mVariables[k];
            value = evaluated.isNull() ? v : std::move(evaluated);
            if (!k.starts_with('$') || k.ends_with("|default")) return;
            if (value.string()) {
                out.mShadowedStrings.erase(k);
            } else if (const auto prior = parent.find(k); prior != parent.end() && prior->second.string()) {
                out.mShadowedStrings[k] = prior->second;
            }
        };
        auto env = out.mVariables;
        for (const auto& [k, v] : locals) {
            if (budget.mExceeded) break;
            auto value = evaluate(v, env, this->mSwitches, nullptr, budget, out.mExpressionMemo, &out.mIssues, &out.mScopeIssues);
            assign(k, v, std::move(value));
        }
        const auto apply = [&](const DefValue& entry) {
            if (!budget.take(1)) return;
            const auto condition = entry.get("requires");
            if (!entry.object()) return;
            Evaluation guard{
                out.mVariables, this->mSwitches, &bag, budget, out.mExpressionMemo, &out.mIssues, &out.mScopeIssues
            };
            auto evaluated = guard.read(condition);
            if (!requiresTrue(evaluated.mReady ? evaluated.mValue : condition)) return;
            for (const auto& [k, v] : *entry.object()) {
                if (!budget.take(k.size() + 1)) return;
                if (out.mVariables.size() >= MaxVariables && !out.mVariables.contains(k)) {
                    budget.mExceeded = true;
                    return;
                }
                auto value = evaluate(
                    v, out.mVariables, this->mSwitches, nullptr, budget, out.mExpressionMemo, &out.mIssues, &out.mScopeIssues
                );
                assign(k, v, std::move(value));
            }
        };
        const auto entries = first(out, "variables");
        if (entries.array())
            for (const auto& entry : *entries.array())
                apply(entry);
        else
            apply(entries);
        if (budget.mExceeded) {
            out.mIssues.push_back(DefIssue::Limit);
            return out;
        }
        auto ignored = this->property(out, "ignored", &out.mIssues, &out.mScopeIssues);
        const auto* i = std::get_if<std::int64_t>(ignored.scalar());
        out.mIgnored = boolean(ignored) || (i && *i != 0);
        if (out.mIgnored) return out;
        auto type = this->property(out, "type", &out.mIssues, &out.mScopeIssues);
        if (type.string() && controlType(*type.string()) != ControlType::Invalid)
            out.mType = *type.string();
        else
            out.mIssues.push_back(DefIssue::UnknownType);
        return out;
    }
    DefValue DefResolver::instanceVariable(std::string_view name, const DefValue& instance, const DefVariables& parent) const {
        auto frame = parent;
        for (const auto& [key, value] : localDeclarations(parent, {}, instance))
            frame[key] = value;
        return this->value(DefValue(UiValue(std::string(name))), frame);
    }
    DefValue DefResolver::value(const DefValue& raw, const DefVariables& variables, DefExpressionMemo* memo) const {
        EvaluationBudget budget;
        DefExpressionMemo local;
        auto result = evaluate(raw, variables, this->mSwitches, nullptr, budget, memo ? *memo : local, nullptr, nullptr);
        return result.isNull() ? raw : result;
    }
    DefValue DefResolver::property(
        const ResolvedControl& control, std::string_view key, std::vector<DefIssue>* issues,
        std::vector<std::pair<DefIssue, std::string>>* scopes
    ) const {
        auto value = first(control, key);
        if (key == "texture") {
            const auto hasUv = [](const DefValue& layer) {
                return layer.object() && (layer.object()->contains("uv") || layer.object()->contains("uv_size"));
            };
            if (hasUv(control.mDefinition) || hasUv(control.mInstance)) value = texture(control);
        }
        EvaluationBudget budget;
        auto v = evaluate(value, control.mVariables, this->mSwitches, nullptr, budget, control.mExpressionMemo, issues, scopes);
        if (budget.mExceeded && issues && issues->size() < MaxEvaluationDiagnostics) issues->push_back(DefIssue::Limit);
        return v.isNull() ? value : v;
    }
} // namespace perlin::ui::engine::json
