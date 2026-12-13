#pragma once
namespace perlin::ui::engine {
    struct UiServices;
    struct ItemIconKey;
    namespace json {
        class CustomRendererRegistry;
        struct CustomContext;
        [[nodiscard]] ItemIconKey inventoryItemKey(const CustomContext& context);
        void registerInventoryRenderers(CustomRendererRegistry& registry, UiServices& services);
    } // namespace json
} // namespace perlin::ui::engine
