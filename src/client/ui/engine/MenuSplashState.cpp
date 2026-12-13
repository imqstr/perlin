#include "client/ui/engine/MenuSplashState.hpp"
#include "client/ui/engine/util/LenientJson.hpp"
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine {
    std::optional<std::vector<MenuSplashEntry>> readMenuSplashList(std::string_view source) {
        if (source.size() > detail::MaxSplashListBytes) return {};
        auto doc = LenientJson::parse(source);
        if (!doc || !doc->root().isArray() || doc->root().size() > MaxMenuSplashes) return {};
        std::vector<MenuSplashEntry> out;
        for (auto item : doc->root().elements()) {
            const auto text = (item.isObject() ? item.get("text") : item).asString();
            if (!text || text->empty() || text->size() > MaxSplashTextBytes) return {};
            MenuSplashEntry entry{ std::string(*text) };
            auto requirements = item.get("requirements");
            if (requirements.exists()) {
                if (!requirements.isArray() || requirements.size() > MaxSplashRequirements) return {};
                for (auto value : requirements.elements()) {
                    auto key = value.asString();
                    if (!key || key->empty() || key->size() > MaxSplashRequirementBytes) return {};
                    entry.mRequirements.emplace_back(*key);
                }
            }
            out.push_back(std::move(entry));
        }
        return out;
    }
} // namespace perlin::ui::engine
