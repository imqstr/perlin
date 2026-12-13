#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/input/InputScene.hpp"
#include <cstddef>
namespace perlin::ui::engine::json {
    PropertyBag inputBag(const ControlTree& tree, ControlIndex id);
    struct MappingResult {
        ViewRequestBits mBits{};
        bool mMatched{};
    };
    MappingResult routeButton(
        const ControlTree& tree, const InputScene& scene, ControlIndex target, ControlIndex focus, ScreenEventData event,
        bool doublePress, bool modalScreen, IScreenLogic& logic, const UiBehaviourSwitches& switches, std::size_t& frameBudget,
        const PropertyBag* slotRelease = nullptr
    );
} // namespace perlin::ui::engine::json
