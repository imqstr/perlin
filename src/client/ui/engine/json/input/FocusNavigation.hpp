#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/json/screens/ScreenStack.hpp"
#include <cstdint>
#include <glm/vec2.hpp>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::json {
    class FocusNavigation {
    public:
        explicit FocusNavigation(UiBehaviourSwitches switches = {});
        [[nodiscard]] ControlIndex current(const ControlTree& tree) const;
        bool set(ControlTree& tree, ControlIndex index);
        void restoreSelection(ControlTree& tree, ControlIndex index);
        bool named(ControlTree& tree, std::string_view name);
        bool refocus(ControlTree& tree, const LayoutEngine& layout, ControlIndex scope = NoControl);
        bool move(ControlTree& tree, const LayoutEngine& layout, std::uint32_t mappedId, ControlIndex scope = NoControl);
        [[nodiscard]] static std::string_view direction(std::uint32_t mappedId);
        [[nodiscard]] static glm::vec2 cursor(
            const GamepadCursor& event, const UiFrameInputs& frame, const ScreenPolicy& policy, glm::vec2 current,
            const UiBehaviourSwitches& switches
        );

    private:
        struct Identity {
            ControlIndex mIndex{ NoControl };
            std::uint64_t mSerial{};
        };
        struct Memory {
            std::uint64_t mContainer{};
            Identity mChild{};
        };
        UiBehaviourSwitches mSwitches{};
        const ControlTree* mOwner{};
        Identity mCurrent{};
        std::vector<Memory> mLast{};
        bool select(ControlTree& tree, ControlIndex id);
        ControlIndex restore(
            const ControlTree& tree, const LayoutEngine& layout, ControlIndex from, ControlIndex target, ControlIndex scope
        ) const;
    };
} // namespace perlin::ui::engine::json
