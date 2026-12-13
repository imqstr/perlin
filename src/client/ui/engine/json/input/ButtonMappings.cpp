#include "client/ui/engine/json/input/ButtonMappings.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/input/FocusNavigation.hpp"
#include "client/ui/engine/json/input/InputScene.hpp"
#include "client/ui/engine/json/input/SlotCapture.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <string_view>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    PropertyBag inputBag(const ControlTree& tree, ControlIndex id) {
        PropertyBag bag;
        if (!tree.alive(id)) return bag;
        const auto& node = tree.node(id);
        bag.mCollectionName = node.mCollectionName;
        bag.mCollectionIndex = node.mCollectionIndex;
        for (const auto& [key, value] : node.mBag) {
            const auto hash = fnv1a32Hash(key);
            if (value.scalar() && !SlotCapture::reservedField(key, hash)) bag.mValues[hash] = *value.scalar();
        }
        bag.mValues.try_emplace(fnv1a32Hash("#control_name"), node.mName);
        return bag;
    }
    namespace {
        std::string_view textField(const DefValue& record, std::string_view key) {
            const auto value = record.get(key);
            return value.string() ? *value.string() : std::string_view{};
        }
        bool boolField(const DefValue& record, std::string_view key, bool fallback = false) {
            const auto value = record.get(key);
            const auto* b = std::get_if<bool>(value.scalar());
            return b ? *b : fallback;
        }
        bool modeMatches(std::string_view condition, InputMode mode) {
            if (condition.empty()) return true;
            if (condition == "gamepad" || condition == "controller") return mode == InputMode::Gamepad;
            if (condition == "not_gamepad") return mode != InputMode::Gamepad;
            if (condition == "touch") return mode == InputMode::Touch;
            if (condition == "mouse") return mode == InputMode::Mouse;
            if (condition == "keyboard") return mode == InputMode::Keyboard;
            if (condition == "keyboard_and_mouse" || condition == "keyboard_mouse")
                return mode == InputMode::Keyboard || mode == InputMode::Mouse;
            return false;
        }
        ControlIndex boundary(const ControlTree& tree, ControlIndex id, std::string_view key) {
            for (; tree.alive(id); id = tree.node(id).mParent)
                if (inputFlag(tree, id, key)) return id;
            return NoControl;
        }
    } // namespace
    MappingResult routeButton(
        const ControlTree& tree, const InputScene& scene, ControlIndex target, ControlIndex focus, ScreenEventData event,
        bool doublePress, bool modalScreen, IScreenLogic& logic, const UiBehaviourSwitches& switches, std::size_t& frameBudget,
        const PropertyBag* slotRelease
    ) {
        MappingResult result;
        if (!tree.alive(target)) return result;
        std::vector<ControlIndex> owners;
        std::vector<bool> inPath(tree.capacity());
        for (auto p = target; tree.alive(p); p = tree.node(p).mParent) {
            owners.push_back(p);
            inPath[p] = true;
        }
        for (auto it = scene.listeners().rbegin(); it != scene.listeners().rend(); ++it)
            if (!inPath[*it]) owners.push_back(*it);
        constexpr std::size_t MaxMappings{ 32768 };
        std::size_t work{};
        for (const bool first : { true, false }) {
            if (first && event.mState != ButtonState::Up) continue;
            for (const auto owner : owners) {
                const auto mappings = tree.property(owner, "button_mappings");
                if (!mappings.array() || !inputAvailable(tree, owner)) continue;
                for (const auto& record : *mappings.array()) {
                    if (++work > MaxMappings || frameBudget == 0) return result;
                    --frameBudget;
                    if (!record.object() || boolField(record, "ignored")) continue;
                    if (first != (event.mState == ButtonState::Up && boolField(record, "button_up_right_of_first_refusal")))
                        continue;
                    auto from = textField(record, "from_button_id"), to = textField(record, "to_button_id"),
                         kind = textField(record, "mapping_type"), scope = textField(record, "scope");
                    if (from.empty() || to.empty() || fnv1a32Hash(from) != event.mFromButtonId) continue;
                    if (!kind.empty() && kind != "pressed" && kind != "focused" && kind != "double_pressed") continue;
                    if (kind == "double_pressed" && !doublePress) continue;
                    if (kind == "focused" && (focus == NoControl || !inputDescendant(tree, focus, owner))) continue;
                    if (!modeMatches(textField(record, "input_mode_condition"), event.mInputMode)) continue;
                    const bool ignore = boolField(record, "ignore_input_scope");
                    if (!ignore) {
                        if (!scene.admits(tree, owner) && !inputDescendant(tree, target, owner)) continue;
                        const auto scopeOwner = boolField(record, "alternate_input_scope") ? tree.node(owner).mParent : owner;
                        if (scope == "gamepad" && event.mInputMode != InputMode::Gamepad) continue;
                        if (scope == "not_gamepad" && event.mInputMode == InputMode::Gamepad) continue;
                        if (scope == "controller" && switches.mControllerScopeRequiresGamepad
                            && event.mInputMode != InputMode::Gamepad)
                            continue;
                        if (scope == "modal" && !modalScreen && boundary(tree, target, "modal") == NoControl) continue;
                        if (scope == "inline_modal") {
                            const auto group = boundary(tree, target, "inline_modal");
                            if (group == NoControl || group != boundary(tree, scopeOwner, "inline_modal")) continue;
                        }
                        if (!scope.empty() && scope != "controller" && scope != "gamepad" && scope != "not_gamepad"
                            && scope != "modal" && scope != "inline_modal")
                            continue;
                        if (!inPath[owner] && scope.empty() && !inputFlag(tree, owner, "always_listen_to_input")
                            && !(
                                inputFlag(tree, owner, "always_handle_controller_direction")
                                && !FocusNavigation::direction(event.mId).empty()
                            )
                            && !(kind == "focused" && owner == focus))
                            continue;
                    }
                    result.mMatched = true;
                    auto mapped = event;
                    mapped.mKind = ScreenEventKind::Button;
                    mapped.mId = fnv1a32Hash(to);
                    mapped.mHandleSelection = boolField(record, "handle_select", true);
                    mapped.mHandleDeselection = boolField(record, "handle_deselect", true);
                    if (!inPath[owner]) mapped.mBag = inputBag(tree, owner);
                    if (slotRelease && inPath[owner]) mapped.mBag = *slotRelease;
                    result.mBits |= logic.sendEvent(mapped);
                    if (!logic.alive() || result.mBits & (ConsumeQueue | ConsumeDispatch)) return result;
                    if (mapped.mInteracted && mapped.mState == ButtonState::Up) {
                        mapped.mKind = ScreenEventKind::ButtonInteracted;
                        if (slotRelease && inPath[owner]) mapped.mBag = event.mBag;
                        result.mBits |= logic.sendEvent(mapped);
                    }
                    if (boolField(record, "consume_event")) result.mBits |= ConsumeDispatch;
                    if (!logic.alive() || result.mBits & (ConsumeQueue | ConsumeDispatch)) return result;
                }
            }
        }
        return result;
    }
} // namespace perlin::ui::engine::json
