#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefResolver.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include <cstddef>
#include <expected>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t TreeWorkLimit{ 32U << 20 };
        DefValue resolveParts(
            const DefResolver& resolver, const DefVariables& frame, DefExpressionMemo& memo, const DefValue& raw,
            std::size_t depth, std::size_t& work, bool& failed
        ) {
            if (failed || depth >= 64 || work >= TreeWorkLimit) {
                failed = true;
                return {};
            }
            ++work;
            auto v = raw;
            if ((raw.string() && !raw.isLiteralText() && (raw.string()->starts_with('$') || raw.string()->starts_with('(')))
                || !raw.get("__string").isNull())
                v = resolver.value(raw, frame, &memo);
            if (v.array()) {
                DefValue::Array out;
                for (const auto& item : *v.array()) {
                    out.push_back(resolveParts(resolver, frame, memo, item, depth + 1, work, failed));
                    if (failed) return {};
                }
                return DefValue(std::move(out));
            }
            if (v.object()) {
                DefVariables scoped;
                DefExpressionMemo childMemo;
                const DefVariables* effective = &frame;
                for (const auto& [key, value] : *v.object())
                    if (key.starts_with('$')) {
                        if (effective == &frame) {
                            scoped = frame;
                            effective = &scoped;
                        }
                        scoped[key] = value;
                    }
                auto& effectiveMemo = effective == &frame ? memo : childMemo;
                DefValue::Object out;
                for (const auto& [key, value] : *v.object()) {
                    if (key.size() + 1 > TreeWorkLimit - work) {
                        failed = true;
                        return {};
                    }
                    work += key.size() + 1;
                    if (key == "factory_variables")
                        out.emplace(key, resolver.value(value, *effective, &effectiveMemo));
                    else
                        out.emplace(key, resolveParts(resolver, *effective, effectiveMemo, value, depth + 1, work, failed));
                    if (failed) return {};
                }
                return DefValue(std::move(out));
            }
            if (v.cost() > TreeWorkLimit - work) {
                failed = true;
                return {};
            }
            work += v.cost();
            return v;
        }
    } // namespace
    DefValue ControlTree::animationDefinition(ControlIndex owner, const FlatDefinition& definition) const {
        if (!this->alive(owner)) return {};
        auto& scope = this->node(owner).mAnimationScope;
        const DefResolver resolver(*this->mDefinitions, this->mSwitches);
        std::size_t cost{};
        bool failed{};
        DefExpressionMemo memo;
        return resolveParts(resolver, scope ? *scope : this->mGlobals, memo, definition.mFields, 0, cost, failed);
    }
    void ControlTree::specialize(
        ControlNode& n, const ResolvedControl& control, const ControlDef* base, const ControlDef* own, Work& work
    ) const {
        const DefResolver resolver(*this->mDefinitions, this->mSwitches);
        const auto apply = [&](const DefValue& layer, const ControlDef* def) {
            if (!layer.object()) return;
            ControlDef local;
            if (!def) {
                local = compileControl(layer);
                def = &local;
            }
            for (const auto& property : def->mProperties) {
                const auto& field = property.mKey;
                const auto& raw = property.mValue;
                if (&layer == &control.mDefinition && !control.mInstance.get(field).isNull()) continue;
                if (raw.cost() > TreeWorkLimit - work.mCost) {
                    work.mFailed = true;
                    break;
                }
                work.mCost += raw.cost();
                DefValue value;
                std::shared_ptr<const ExprProgram> program;
                if (def) {
                    auto it = def->mExpressions.find(field);
                    if (it != def->mExpressions.end()) program = it->second;
                }
                if (field == "texture") {
                    value = resolver.property(control, field);
                    if (value != raw || value.isLiteralText()) program.reset();
                } else if (program)
                    value = raw;
                else if (field == "factory_variables")
                    value = resolver.value(raw, control.mVariables, &control.mExpressionMemo);
                else if (!property.mScoped)
                    value = raw;
                else
                    value = resolveParts(resolver, control.mVariables, control.mExpressionMemo, raw, 0, work.mCost, work.mFailed);
                if (!program && value.string() && !value.isLiteralText()
                    && (value.string()->starts_with('#') || value.string()->starts_with('('))) {
                    auto compiled = ExprCompiler::compileWithLookup(
                        *value.string(), [&](std::string_view var) -> std::expected<UiValue, ExprError> {
                            auto scalar =
                                resolver.value(DefValue(UiValue(std::string(var))), control.mVariables, &control.mExpressionMemo);
                            if (!scalar.scalar()
                                || (scalar.string() && !scalar.isLiteralText() && scalar.string()->starts_with('$')))
                                return std::unexpected(ExprError::MissingVariable);
                            return *scalar.scalar();
                        }
                    );
                    if (compiled) program = std::make_shared<const ExprProgram>(std::move(*compiled));
                }
                if (program) {
                    if (program->bindingNames().empty()) {
                        if (const auto* cached = control.mExpressionMemo.find(program->source(), false))
                            value = cached->mValue;
                        else if (auto result = program->evaluate({}, this->mSwitches)) {
                            value = DefValue(std::move(*result)).literalText();
                            control.mExpressionMemo.remember(program->source(), value, false);
                        }
                    } else
                        n.mExpressions[field] = std::move(program);
                }
                n.mProperties[field] = std::move(value);
            }
        };
        apply(control.mDefinition, base);
        if (!work.mFailed) apply(control.mInstance, own);
        if (n.mProperties.contains("anims")) n.mAnimationScope = std::make_shared<const DefVariables>(control.mVariables);
        const auto bindings = n.mProperties.find("bindings");
        if (bindings == n.mProperties.end() || !bindings->second.array()) return;
        for (const auto& record : *bindings->second.array()) {
            for (const auto field : { "binding_name", "source_property_name" }) {
                const auto source = record.get(field);
                if (!source.string() || !source.string()->starts_with('(') || source.string()->find('$') == std::string::npos
                    || n.mBindingExpressions.contains(*source.string()))
                    continue;
                auto program = ExprCompiler::compileWithLookup(
                    *source.string(), [&](std::string_view key) -> std::expected<UiValue, ExprError> {
                        auto value =
                            resolver.value(DefValue(UiValue(std::string(key))), control.mVariables, &control.mExpressionMemo);
                        if (!value.scalar() || (value.string() && !value.isLiteralText() && value.string()->starts_with('$')))
                            return std::unexpected(ExprError::MissingVariable);
                        return *value.scalar();
                    }
                );
                if (program)
                    n.mBindingExpressions.emplace(*source.string(), std::make_shared<const ExprProgram>(std::move(*program)));
            }
        }
    }
} // namespace perlin::ui::engine::json
