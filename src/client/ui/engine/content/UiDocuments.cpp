#include "client/ui/engine/content/UiContent.hpp"

#include "client/ui/engine/content/PackParsing.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/util/JsonNumber.hpp"
#include "client/ui/engine/util/LenientJson.hpp"
#include "client/ui/engine/util/ResourcePath.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

namespace perlin::ui::engine::content {
    std::span<const UiDocument> UiDocumentSet::globals() const {
        const auto found = this->mByPath.find("ui/_global_variables.json");
        if (found == this->mByPath.end()) return {};
        return found->second;
    }

    UiDocumentSet buildUiDocumentSet(std::span<const UiPackInput> packsLowestFirst) {
        UiDocumentSet out{};
        std::set<std::string, std::less<>> seen{};
        detail::DomBudget budget{};
        std::size_t files{};
        constexpr std::size_t MaxDiagnostics{ 256 };
        const auto report = [&](ContentError error) {
            if (out.mErrors.size() < MaxDiagnostics)
                out.mErrors.push_back(std::move(error));
            else if (out.mErrors.size() == MaxDiagnostics)
                out.mErrors.push_back({ ContentIssue::Limit, error.mPackIndex, {}, {} });
        };
        bool manifestLimited{};
        if (packsLowestFirst.size() > detail::MaxPackLayers) {
            out.mErrors.push_back({ ContentIssue::Limit, 0, {}, {} });
            return out;
        }
        for (const auto& pack : packsLowestFirst) {
            if (pack.mFiles.size() > detail::MaxPackFiles - files) {
                report({ ContentIssue::Limit, pack.mPackIndex, {}, {} });
                break;
            }
            files += pack.mFiles.size();
            for (const auto& file : pack.mFiles) {
                const std::string_view path = file.mPath;
                if (!path.starts_with("ui/") || !path.ends_with(".json")) continue;
                if (!validPackPath(path)) {
                    report({ ContentIssue::InvalidPath, pack.mPackIndex, std::string(path.substr(0, MaxPackPath)), {} });
                    continue;
                }
                auto json = budget.parse(file, pack.mPackIndex);
                if (!json) {
                    report(std::move(json.error()));
                    continue;
                }
                const auto root = json->root();
                if (path == "ui/_ui_defs.json") {
                    const auto add = [&](LenientValue item) {
                        if (manifestLimited) return;
                        auto name = item.asString();
                        if (!name || !name->starts_with("ui/") || !name->ends_with(".json") || !validPackPath(*name)) return;
                        if (seen.size() == detail::MaxPackFiles) {
                            if (!seen.contains(*name)) {
                                manifestLimited = true;
                                report({ ContentIssue::Limit, pack.mPackIndex, file.mPath, {} });
                            }
                        } else if (seen.emplace(*name).second)
                            out.mUiDefs.emplace_back(*name);
                    };
                    const auto list = root.isObject() ? root.get("ui_defs") : root;
                    if (list.isArray()) {
                        for (auto item : list.elements())
                            add(item);
                    } else
                        add(list);
                }
                out.mByPath[file.mPath].push_back({ pack.mPackIndex, std::move(*json) });
            }
        }
        return out;
    }
    std::optional<NineSlice> parseNineSlice(const LenientValue& root) {
        const auto field = root.get("nineslice_size");
        NineSlice result{};
        if (const auto scalar = jsonNonnegativeFloat(field))
            result.mMargins = glm::vec4{ *scalar };
        else {
            if (!field.isArray() || (field.size() != 2 && field.size() != 4)) return {};
            const auto left = jsonNonnegativeFloat(field.at(0));
            const auto top = jsonNonnegativeFloat(field.at(1));
            if (!left || !top) return {};
            result.mMargins = { *left, *top, 0.f, 0.f };
            if (field.size() == 4) {
                const auto right = jsonNonnegativeFloat(field.at(2));
                const auto bottom = jsonNonnegativeFloat(field.at(3));
                if (!right || !bottom) return {};
                result.mMargins.z = *right;
                result.mMargins.w = *bottom;
            }
        }
        const auto base = root.get("base_size");
        if (base.exists()) {
            if (!base.isArray() || base.size() != 2) return {};
            const auto width = jsonNonnegativeFloat(base.at(0)), height = jsonNonnegativeFloat(base.at(1));
            if (!width || !height || *width == 0 || *height == 0) return {};
            result.mBaseSize = { *width, *height };
        }
        return result;
    }
} // namespace perlin::ui::engine::content
