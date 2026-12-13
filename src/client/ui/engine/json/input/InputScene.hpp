#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include <glm/vec2.hpp>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::json {
    bool inputFlag(const ControlTree& tree, ControlIndex id, std::string_view key, bool fallback = false);
    bool inputAvailable(const ControlTree& tree, ControlIndex id);
    bool inputDescendant(const ControlTree& tree, ControlIndex id, ControlIndex ancestor);
    struct PointerHit {
        ControlIndex mTarget{ NoControl };
        ControlIndex mLocked{ NoControl };
    };
    class InputScene {
    public:
        void prepare(
            const ControlTree& tree, const LayoutEngine& layout, const UiFrameInputs& frame, const UiBehaviourSwitches& switches
        );
        [[nodiscard]] PointerHit hit(const ControlTree& tree, const LayoutEngine& layout, glm::vec2 point, InputMode mode) const;
        [[nodiscard]] ControlIndex modal() const {
            return this->mModal;
        }
        [[nodiscard]] bool admits(const ControlTree& tree, ControlIndex id) const;
        [[nodiscard]] const std::vector<ControlIndex>& listeners() const {
            return this->mListeners;
        }

    private:
        std::vector<ControlIndex> mTargets{};
        std::vector<ControlIndex> mListeners{};
        ControlIndex mModal{ NoControl };
    };
} // namespace perlin::ui::engine::json
