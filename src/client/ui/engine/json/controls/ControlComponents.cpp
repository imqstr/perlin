#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
namespace perlin::ui::engine::json {
    namespace {
        template <class Visitor>
        void componentFields(Visitor&& visit) {
            visit(std::type_identity<ButtonComponent>{}, "default_control", "hover_control", "pressed_control", "locked_control");
            visit(std::type_identity<CustomRenderComponent>{}, "renderer");
            visit(std::type_identity<CollectionComponent>{}, "collection_name");
            visit(std::type_identity<DropdownComponent>{}, "dropdown_name", "dropdown_content_control", "dropdown_area");
            visit(std::type_identity<TextEditComponent>{}, "text_box_name", "text_type", "max_length", "text_control");
            visit(std::type_identity<FactoryComponent>{}, "factory", "control_ids", "control_name", "factory_variables");
            visit(
                std::type_identity<GridComponent>{},
                "grid_dimensions",
                "maximum_grid_items",
                "grid_item_template",
                "grid_fill_direction"
            );
            visit(std::type_identity<SpriteComponent>{}, "texture", "uv", "uv_size", "color", "nineslice_size", "tiled");
            visit(std::type_identity<GestureComponent>{}, "gesture_tracking_button");
            visit(std::type_identity<TextComponent>{}, "text", "font_type", "font_scale_factor", "color", "localize");
            visit(std::type_identity<ScreenComponent>{}, "render_only_when_topmost", "absorbs_input");
            visit(std::type_identity<ScrollViewComponent>{}, "scroll_speed", "scroll_content", "scroll_view_port");
            visit(std::type_identity<SelectionWheelComponent>{}, "slice_count", "inner_radius", "outer_radius", "state_controls");
            visit(std::type_identity<SliderComponent>{}, "slider_name", "slider_steps", "slider_direction");
            visit(std::type_identity<SliderBoxComponent>{}, "indent_control", "default_control");
            visit(std::type_identity<StackPanelComponent>{}, "orientation", "use_child_anchors", "use_priority");
            visit(std::type_identity<ToggleComponent>{}, "toggle_name", "toggle_default_state", "radio_toggle_group");
            visit(std::type_identity<ImageCyclingComponent>{}, "images");
            visit(std::type_identity<TextCyclingComponent>{}, "text_labels");
            visit(std::type_identity<PageIndicatorGridComponent>{}, "grid_item_when_current", "grid_item_when_not_current");
            visit(std::type_identity<TooltipTriggerComponent>{}, "tooltip_name", "tooltip_area");
            visit(std::type_identity<FocusComponent>{}, "focus_identifier", "focus_enabled");
            visit(std::type_identity<InputComponent>{}, "button_mappings");
            visit(std::type_identity<SoundComponent>{}, "sound_name", "sounds");
            visit(std::type_identity<TtsComponent>{}, "tts_name");
            visit(std::type_identity<AnimationsComponent>{}, "anims");
            visit(std::type_identity<FocusContainerComponent>{}, "focus_container", "focus_container_custom");
            visit(std::type_identity<ToggleGroupComponent>{}, "toggle_manage_groups", "toggle_manager_behavior");
            visit(std::type_identity<SliderGroupComponent>{}, "slider_manage_groups", "slider_manager_behavior");
            visit(std::type_identity<CollectionItemComponent>{}, "collection_index", "ignoreCollectionItem");
            visit(std::type_identity<GridItemComponent>{}, "grid_position");
            visit(std::type_identity<TtsContainerComponent>{}, "ttsSectionContainer");
            visit(std::type_identity<DebugRendererComponent>{}, "debug");
            visit(std::type_identity<LayoutComponent>{}, "size", "offset", "min_size", "max_size", "anchor_from", "anchor_to");
            visit(std::type_identity<DataBindingComponent>{}, "bindings");
        }
    } // namespace
    void refreshComponents(ComponentTables& tables, ControlIndex index, ComponentMask mask, const DefValue::Object& fields) {
        const auto field = [&](std::string_view key) {
            const auto it = fields.find(key);
            return it == fields.end() ? DefValue{} : it->second;
        };
        componentFields([&]<class T>(std::type_identity<T>, const auto... keys) {
            if (mask.test(static_cast<std::size_t>(T::Kind)))
                std::get<ComponentArray<T>>(tables).assign(index, T{ field(keys)... });
        });
    }
    bool componentProperty(ComponentMask mask, std::string_view key) {
        bool found{};
        componentFields([&]<class T>(std::type_identity<T>, const auto... keys) {
            if (!found && mask.test(static_cast<std::size_t>(T::Kind))) found = ((key == keys) || ...);
        });
        return found;
    }
    void eraseComponents(ComponentTables& tables, ControlIndex index) {
        std::apply([index](auto&... table) { (table.erase(index), ...); }, tables);
    }
} // namespace perlin::ui::engine::json
