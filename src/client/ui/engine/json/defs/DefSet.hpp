#pragma once
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefMerger.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui::engine::json {
    struct FlatDefinition {
        std::string mNamespace{};
        std::string mSource{};
        std::string mControlsNamespace{};
        DefValue mFields{};
    };
    class DefSet {
    public:
        [[nodiscard]] static std::shared_ptr<const DefSet>
        build(const content::UiDocumentSet& content, const UiBehaviourSwitches& switches);
        [[nodiscard]] bool hasNamespace(std::string_view name) const {
            return this->mNamespaces.contains(name);
        }
        [[nodiscard]] const FlatDefinition* find(std::string_view qualified) const;
        [[nodiscard]] const auto& entries() const {
            return this->mDefinitions;
        }
        [[nodiscard]] const auto& unavailable() const {
            return this->mUnavailable;
        }
        [[nodiscard]] const auto& errors() const {
            return this->mErrors;
        }
        [[nodiscard]] const auto& globals() const {
            return this->mGlobals;
        }
        [[nodiscard]] std::array<double, 4> formatColor(std::string_view key) const;
        [[nodiscard]] std::size_t mergedFiles() const {
            return this->mMergedFiles;
        }

        [[nodiscard]] const ControlCatalogue& controls() const {
            return this->mControls;
        }

    private:
        ControlCatalogue mControls{};
        std::set<std::string, std::less<>> mNamespaces{};
        std::map<std::string, FlatDefinition, std::less<>> mDefinitions{};
        std::vector<DefError> mErrors{};
        std::map<std::string, DefIssue, std::less<>> mUnavailable{};
        DefValue mGlobals{};
        std::size_t mMergedFiles{};
    };
} // namespace perlin::ui::engine::json
