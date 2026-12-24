#include "world/container/ContainerKind.hpp"
#include "world/inventory/request/Actions.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string_view>

namespace perlin::server::stackrequest {
    namespace {
        // The number of a dye in a banner's pattern.
        std::optional<int> PatternColor(std::string_view dye) {
            static constexpr std::string_view kDyes[] = {
                "black", "red",  "green", "brown",  "blue",       "purple",  "cyan",   "light_gray",
                "gray",  "pink", "lime",  "yellow", "light_blue", "magenta", "orange", "white"};
            if (dye == "minecraft:ink_sac")
                return 0;
            if (dye == "minecraft:cocoa_beans")
                return 3;
            if (dye == "minecraft:lapis_lazuli")
                return 4;
            if (dye == "minecraft:bone_meal")
                return 15;
            if (!dye.starts_with("minecraft:") || !dye.ends_with("_dye"))
                return std::nullopt;
            const auto found = std::ranges::find(kDyes, dye.substr(10, dye.size() - 14));
            return found == std::end(kDyes) ? std::nullopt
                                            : std::optional(static_cast<int>(found - std::begin(kDyes)));
        }
    }

    bool Weave(StackWork& work, const Action& action) {
        const ItemStack& banner = work.inventory.craft[9];
        const std::string name = ItemNameOf(banner.networkId);
        const auto color = PatternColor(ItemNameOf(work.inventory.craft[10].networkId));
        if (work.inventory.containerKind != container::Loom || !work.OpenResult(Slot::LoomResult) ||
            banner.Empty() || (name != "minecraft:banner" && !name.ends_with("_banner")) || !color ||
            action.pattern.empty() || action.pattern.size() > 64 || banner.patterns.size() >= 6 ||
            !work.Require(Slot::LoomInput, 9, 1) || !work.Require(Slot::LoomDye, 10, 1))
            return false;
        ItemStack made = banner;
        made.patterns.emplace_back(action.pattern, *color);
        work.Offer(std::move(made));
        return true;
    }
}
