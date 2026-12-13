#pragma once
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui::engine::json {
    enum class DefIssue {
        InvalidDocument = 2,
        PathMissing,
        ControlMissing,
        ArrayNameMissing,
        SelectorMissing,
        ValueMissing,
        OperationMissing,
        UnknownOperation,
        MissingBase,
        Cycle,
        UnknownType,
        MissingVariable,
        Limit
    };
    struct DefError {
        DefIssue mIssue{};
        std::string mPath{};
        std::string mKey{};
        std::uint32_t mPackIndex{};
    };
    struct MergedFile {
        DefValue mRoot{};
        std::vector<DefError> mErrors{};
    };
    class DefMerger {
    public:
        [[nodiscard]] static MergedFile
        merge(std::string_view path, std::span<const content::UiDocument> documents, const UiBehaviourSwitches& switches);
        [[nodiscard]] static DefValue mergeGlobals(std::span<const content::UiDocument> documents);
    };
} // namespace perlin::ui::engine::json
