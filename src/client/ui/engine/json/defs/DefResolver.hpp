#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/defs/DefMerger.hpp"
#include "client/ui/engine/json/defs/DefSet.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json {
    using DefVariables = DefValue::Object;
    class DefExpressionMemo {
    public:
        struct Result {
            DefValue mValue{};
            bool mReadsBag{};
        };
        [[nodiscard]] const Result* find(std::string_view text, bool hasBag) const;
        void remember(std::string_view text, DefValue value, bool readsBag);

    private:
        std::map<std::string, Result, std::less<>> mEntries{};
        std::size_t mBytes{};
    };
    struct ResolvedControl {
        mutable DefExpressionMemo mExpressionMemo{};
        DefValue mInstance{};
        DefValue mDefinition{};
        DefVariables mVariables{};
        DefVariables mShadowedStrings{};
        std::string mType{};
        std::string mControlsNamespace{};
        std::vector<DefIssue> mIssues{};
        std::vector<std::pair<DefIssue, std::string>> mScopeIssues{};
        bool mIgnored{};
        [[nodiscard]] bool active() const;
    };
    class DefResolver {
    public:
        DefResolver(const DefSet& definitions, UiBehaviourSwitches switches);
        [[nodiscard]] DefVariables globals(const UiGlobalVariables& native, const UiVariableScope& screen) const;
        [[nodiscard]] ResolvedControl resolve(
            std::string_view nameSpace, std::string_view key, const DefValue& instance, const DefVariables& parent,
            const PropertyBag& bag = {}
        ) const;
        [[nodiscard]] DefValue
        instanceVariable(std::string_view name, const DefValue& instance, const DefVariables& parent) const;
        [[nodiscard]] DefValue value(const DefValue& raw, const DefVariables& variables, DefExpressionMemo* memo = nullptr) const;
        [[nodiscard]] DefValue property(
            const ResolvedControl& control, std::string_view key, std::vector<DefIssue>* issues = nullptr,
            std::vector<std::pair<DefIssue, std::string>>* scopes = nullptr
        ) const;

    private:
        const DefSet& mDefinitions;
        UiBehaviourSwitches mSwitches{};
    };
} // namespace perlin::ui::engine::json
