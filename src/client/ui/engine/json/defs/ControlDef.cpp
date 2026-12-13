#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    ControlType controlType(std::string_view name) {
        constexpr std::array<std::string_view, 24> names{ "button",
                                                          "custom",
                                                          "collection_panel",
                                                          "dropdown",
                                                          "edit_box",
                                                          "factory",
                                                          "grid",
                                                          "image",
                                                          "input_panel",
                                                          "label",
                                                          "panel",
                                                          "screen",
                                                          "scrollbar_box",
                                                          "scroll_track",
                                                          "scroll_view",
                                                          "selection_wheel",
                                                          "slider",
                                                          "slider_box",
                                                          "stack_panel",
                                                          "toggle",
                                                          "image_cycler",
                                                          "label_cycler",
                                                          "grid_page_indicator",
                                                          "tooltip_trigger" };
        auto it = std::ranges::find(names, name);
        return it == names.end() ? ControlType::Invalid : static_cast<ControlType>(1 + (it - names.begin()));
    }
    ComponentMask componentMask(ControlType type, const DefValue& fields) {
        ComponentMask mask;
        auto add = [&](ComponentKind kind) { mask.set(static_cast<std::size_t>(kind)); };
        if (type == ControlType::Invalid) return mask;
        add(ComponentKind::Layout);
        if (type != ControlType::Factory) add(ComponentKind::DataBinding);
        switch (type) {
        case ControlType::Button:
            add(ComponentKind::Button);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            break;
        case ControlType::Custom:
            add(ComponentKind::CustomRender);
            break;
        case ControlType::CollectionPanel:
            add(ComponentKind::Collection);
            break;
        case ControlType::Dropdown:
            add(ComponentKind::Dropdown);
            add(ComponentKind::Toggle);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            break;
        case ControlType::EditBox:
            add(ComponentKind::Button);
            add(ComponentKind::TextEdit);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            break;
        case ControlType::Factory:
            add(ComponentKind::Factory);
            break;
        case ControlType::Grid:
            add(ComponentKind::Grid);
            add(ComponentKind::Focus);
            break;
        case ControlType::Image:
            add(ComponentKind::Sprite);
            break;
        case ControlType::InputPanel:
            add(ComponentKind::Gesture);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            break;
        case ControlType::Label:
            add(ComponentKind::Text);
            break;
        case ControlType::Panel:
            break;
        case ControlType::Screen:
            add(ComponentKind::Screen);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            break;
        case ControlType::ScrollbarBox:
            add(ComponentKind::Input);
            break;
        case ControlType::ScrollTrack:
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            break;
        case ControlType::ScrollView:
            add(ComponentKind::ScrollView);
            add(ComponentKind::Input);
            break;
        case ControlType::SelectionWheel:
            add(ComponentKind::SelectionWheel);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            break;
        case ControlType::Slider:
            add(ComponentKind::Slider);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            break;
        case ControlType::SliderBox:
            add(ComponentKind::SliderBox);
            add(ComponentKind::Input);
            break;
        case ControlType::StackPanel:
            add(ComponentKind::Collection);
            add(ComponentKind::StackPanel);
            break;
        case ControlType::Toggle:
            add(ComponentKind::Toggle);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            break;
        case ControlType::ImageCycler:
            add(ComponentKind::Sprite);
            add(ComponentKind::ImageCycling);
            add(ComponentKind::Input);
            break;
        case ControlType::LabelCycler:
            add(ComponentKind::Text);
            add(ComponentKind::TextCycling);
            add(ComponentKind::Input);
            add(ComponentKind::Tts);
            break;
        case ControlType::GridPageIndicator:
            add(ComponentKind::Grid);
            add(ComponentKind::PageIndicatorGrid);
            add(ComponentKind::Focus);
            break;
        case ControlType::TooltipTrigger:
            add(ComponentKind::Gesture);
            add(ComponentKind::TooltipTrigger);
            add(ComponentKind::Focus);
            add(ComponentKind::Input);
            add(ComponentKind::Sound);
            add(ComponentKind::Tts);
            break;
        default:
            break;
        }
        if (!fields.get("factory").isNull() || !fields.get("control_ids").isNull() || !fields.get("factory_variables").isNull())
            add(ComponentKind::Factory);
        if (!fields.get("anims").isNull()) add(ComponentKind::Animations);
        if (!fields.get("focus_container").isNull() || !fields.get("focus_container_custom").isNull())
            add(ComponentKind::FocusContainer);
        if (!fields.get("toggle_manage_groups").isNull() || !fields.get("toggle_manager_behavior").isNull())
            add(ComponentKind::ToggleGroup);
        if (!fields.get("slider_manage_groups").isNull() || !fields.get("slider_manager_behavior").isNull())
            add(ComponentKind::SliderGroup);
        if (!fields.get("collection_index").isNull() || !fields.get("ignoreCollectionItem").isNull())
            add(ComponentKind::CollectionItem);
        if (!fields.get("grid_position").isNull()) add(ComponentKind::GridItem);
        if (!fields.get("ttsSectionContainer").isNull()) add(ComponentKind::TtsContainer);
        if (!fields.get("debug").isNull()) add(ComponentKind::DebugRenderer);
        return mask;
    }
    std::vector<BindingSlotDef> compileBindingSlots(const DefValue& entries) {
        std::vector<BindingSlotDef> slots;
        if (!entries.array()) return slots;
        for (const auto& record : *entries.array()) {
            if (!record.object()) continue;
            BindingSlotDef slot;
            slot.mRecord = record;
            auto name = record.get("binding_name");
            if (name.string()) slot.mName = fnv1a32Hash(*name.string());
            auto overrideName = record.get("binding_name_override");
            if (overrideName.string()) slot.mOverride = fnv1a32Hash(*overrideName.string());
            auto type = record.get("binding_type");
            if (type.string()) slot.mType = *type.string();
            auto condition = record.get("binding_condition");
            if (condition.string()) slot.mCondition = *condition.string();
            slots.push_back(std::move(slot));
        }
        return slots;
    }
    namespace {
        bool needsFrame(const DefValue& v) {
            if (v.string()) return !v.isLiteralText() && (v.string()->starts_with('$') || v.string()->starts_with('('));
            if (v.array()) return std::ranges::any_of(*v.array(), needsFrame);
            if (v.object())
                return !v.get("__string").isNull() || std::ranges::any_of(*v.object(), [](const auto& entry) {
                    return entry.first.starts_with('$') || needsFrame(entry.second);
                });
            return false;
        }
    } // namespace
    ControlDef compileControl(const DefValue& fields) {
        ControlDef def;
        def.mFields = fields;
        const auto type = fields.get("type");
        if (type.string()) def.mType = controlType(*type.string());
        def.mComponents = componentMask(def.mType, fields);
        def.mBindings = fields.get("bindings");
        def.mBindingSlots = compileBindingSlots(def.mBindings);
        def.mAnimations = fields.get("anims");
        def.mFactory = fields.get("factory");
        def.mCollectionTemplate = fields.get("grid_item_template");
        if (fields.object())
            for (const auto& [key, value] : *fields.object()) {
                if (key.starts_with('$') || key == "controls" || key == "variables" || value.isNull()) continue;
                def.mProperties.push_back({ key, value, needsFrame(value) });
                const auto* s = value.string();
                if (!s || value.isLiteralText() || key.starts_with('$') || s->find('$') != s->npos
                    || (!s->starts_with('(') && !s->starts_with('#')))
                    continue;
                auto expr = ExprCompiler::compile(*s, {});
                if (expr) def.mExpressions.emplace(key, std::make_shared<const ExprProgram>(std::move(*expr)));
            }
        auto controls = fields.get("controls");
        const auto append = [&](const DefValue& entry) {
            if (entry.object() && entry.object()->size() == 1) {
                const auto& [name, body] = *entry.object()->begin();
                def.mChildren.emplace_back(name, body.object() ? body : DefValue(DefValue::Object{}));
            } else {
                ++def.mInvalidChildren;
                def.mChildren.emplace_back("", DefValue(DefValue::Object{}));
            }
        };
        if (controls.array())
            for (const auto& entry : *controls.array())
                append(entry);
        else if (controls.object())
            for (const auto& [key, entry] : *controls.object())
                append(entry);
        return def;
    }
    void ControlCatalogue::add(const DefValue& fields) {
        std::vector<DefValue> pending{ fields };
        while (!pending.empty()) {
            auto raw = std::move(pending.back());
            pending.pop_back();
            if (!raw.object() || this->mCompiled.contains(raw.object())) continue;
            constexpr std::size_t MaxFields{ 256U << 20 };
            if (raw.cost() > MaxFields - this->mWork) {
                this->mLimited = true;
                return;
            }
            this->mWork += raw.cost();
            const auto variableLists = [&](const DefValue& declarations) {
                if (!declarations.object()) return;
                for (const auto& [name, value] : *declarations.object()) {
                    if (!name.starts_with('$') || !value.array()) continue;
                    for (const auto& entry : *value.array()) {
                        if (entry.object() && entry.object()->size() == 1 && entry.object()->begin()->second.object())
                            pending.push_back(entry.object()->begin()->second);
                    }
                }
            };
            variableLists(raw);
            const auto conditional = raw.get("variables");
            if (conditional.array())
                for (const auto& entry : *conditional.array())
                    variableLists(entry);
            else
                variableLists(conditional);
            const auto it = this->mCompiled.emplace(raw.object(), compileControl(raw)).first;
            for (const auto& entry : it->second.mChildren)
                pending.push_back(entry.second);
        }
    }
    const ControlDef* ControlCatalogue::find(const DefValue& fields) const {
        auto it = this->mCompiled.find(fields.object());
        return it == this->mCompiled.end() ? nullptr : &it->second;
    }
} // namespace perlin::ui::engine::json
