#pragma once
#include "perlin/abi.hpp"

namespace perlin::entity {
    struct Entity;
}
namespace perlin::session {
    struct ItemStackInfo;
}
namespace perlin::ui {
    struct HudItem;
}

namespace perlin::mods {
    abi::Item ToItem(const session::ItemStackInfo& stack);
    abi::Item ToItem(const ui::HudItem& stack);
    abi::Entity EntitySummary(const entity::Entity& entity);
    abi::Entity EntityDetails(const entity::Entity& entity);
}
