#include "client/ui/engine/json/layout/LabelLayout.hpp"

#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/controls/EditProjection.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
namespace perlin::ui::engine::json {
    const text::TextLayout& labelLayout(
        const ControlTree& tree, ControlIndex id, text::FontSystem& fonts, float wrapWidth, float maxHeight, std::uint32_t color,
        std::optional<std::string_view> display
    ) {
        auto string = [&](std::string_view name) {
            auto v = tree.property(id, name);
            return v.string() ? *v.string() : std::string{};
        };
        auto flag = [&](std::string_view name, bool fallback = false) {
            auto v = tree.property(id, name);
            if (auto b = std::get_if<bool>(v.scalar())) return *b;
            if (auto i = std::get_if<std::int64_t>(v.scalar())) return *i != 0;
            return fallback;
        };
        auto number = [&](std::string_view name, float fallback) {
            auto v = tree.property(id, name);
            if (auto d = std::get_if<double>(v.scalar())) return layoutNumber(*d);
            if (auto i = std::get_if<std::int64_t>(v.scalar())) return layoutNumber(static_cast<double>(*i));
            return fallback;
        };
        text::TextStyle style;
        style.mFont = text::FontAccess::font(fonts, string("font_type"));
        style.mSize = text::FontAccess::size(string("font_size")) * number("font_scale_factor", 1.F);
        style.mLinePadding = number("line_padding", 0.f);
        style.mWrapWidth = wrapWidth;
        style.mColor = color;
        style.mShadow = flag("shadow");
        const auto align = string("text_alignment");
        style.mAlign = align == "center"  ? text::TextAlign::Center
                       : align == "right" ? text::TextAlign::Right
                                          : text::TextAlign::Left;
        text::TextOptions options;
        options.mBackup = text::FontAccess::font(fonts, string("backup_font_type"));
        options.mMaxHeight = maxHeight;
        options.mHideHyphen = flag("hide_hyphen");
        options.mLocalize = flag("localize", true);
        options.mEnableProfanityFilter = flag("enable_profanity_filter");
        if (auto edit = editProjection(tree, id)) {
            if (!edit->mPlaceholder) {
                display = edit->mDisplay;
                options.mEditing = true;
                options.mHideHyphen = true;
                options.mMaxHeight = 0;
                options.mLocalize = false;
                options.mEnableProfanityFilter = false;
            } else if (!edit->mDisplay.empty()) {
                display = std::string_view{};
                options.mLocalize = false;
            }
        }
        text::FontAccess::options(fonts, std::move(options));
        if (display) return fonts.layout(*display, style);
        return fonts.layout(string("text"), style);
    }
} // namespace perlin::ui::engine::json
