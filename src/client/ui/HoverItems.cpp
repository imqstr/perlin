#include "client/ui/HoverItems.hpp"

#include "client/ui/ItemTooltip.hpp"
#include "network/java/1.20.1/Java1201Play.hpp"
#include "network/java/JavaSlot.hpp"

#include <algorithm>
#include <charconv>
#include <ranges>
#include <string_view>

namespace perlin::ui {
    namespace {
        // Names and lore are components from 1.13 and 1.14 on, and formatted text before.
        std::string DisplayText(const std::string& raw) {
            return raw.starts_with('{') || raw.starts_with('"') || raw.starts_with('[')
                       ? java::ChatText(raw)
                       : java::LegacyDisplayText(raw);
        }

        HudItem Describe(const java::ChatHover& hover) {
            HudItem item;
            item.count = 1;
            item.aux = hover.damage;
            int id = 0;
            const char* end = hover.item.data() + hover.item.size();
            if (const auto [at, error] = std::from_chars(hover.item.data(), end, id);
                error == std::errc{} && at == end)
                item.name = java::ItemName(id, hover.damage);
            else
                item.name = hover.item.contains(':') ? hover.item : "minecraft:" + hover.item;

            if (const auto* display = hover.tag.Find("display")) {
                if (const auto* name = display->Find("Name"))
                    item.customName = DisplayText(name->StringOrEmpty());
                if (const auto* lore = display->Find("Lore"))
                    for (const auto& line : lore->ArrayOrEmpty() | std::views::take(128))
                        item.lore.push_back(DisplayText(line.StringOrEmpty()));
            }
            for (const char* key : {"ench", "Enchantments", "StoredEnchantments"}) {
                const auto* enchants = hover.tag.Find(key);
                if (!enchants)
                    continue;
                for (const auto& enchant : enchants->ArrayOrEmpty() | std::views::take(128)) {
                    const auto *kind = enchant.Find("id"), *level = enchant.Find("lvl");
                    if (kind && level)
                        item.enchants.emplace_back(
                            kind->IsNumber() ? static_cast<int>(kind->IntegerOr())
                                             : java::v763::EnchantmentId(kind->StringOrEmpty()),
                            static_cast<int>(std::clamp<int64_t>(level->IntegerOr(), 0, 255)));
                }
            }
            item.enchanted = !item.enchants.empty();
            return item;
        }

        char ColorCode(uint32_t rgb) {
            constexpr uint32_t colors[] = {0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA,
                                           0xFFAA00, 0xAAAAAA, 0x555555, 0x5555FF, 0x55FF55, 0x55FFFF,
                                           0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF};
            const auto found = std::ranges::find(colors, rgb);
            return found == std::end(colors) ? 'f' : "0123456789abcdef"[found - std::begin(colors)];
        }
    }

    void DescribeHoveredItems(java::RichChat& message, bool advanced) {
        const java::ChatHover* last = nullptr;
        std::shared_ptr<const java::ChatHover> written;
        for (auto& action : message.actions) {
            if (!action.hover || action.hover->item.empty())
                continue;
            // Neighbouring parts of a message usually show the same item.
            if (action.hover.get() != last) {
                last = action.hover.get();
                java::ChatHover text;
                for (const auto& line : BuildItemTooltip(Describe(*last), advanced, {}, true)) {
                    if (!text.text.empty())
                        text.text += '\n';
                    java::Code(text.text, 'r');
                    java::Code(text.text, ColorCode(line.color));
                    if (line.italic)
                        java::Code(text.text, 'o');
                    text.text += line.text;
                }
                written = std::make_shared<const java::ChatHover>(std::move(text));
            }
            action.hover = written;
        }
    }
}
