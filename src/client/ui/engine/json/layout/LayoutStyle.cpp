#include "client/ui/engine/json/layout/LayoutEngine.hpp"

#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutAxis.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
namespace perlin::ui::engine::json {
    namespace {
        glm::vec2 anchor(std::string_view key) {
            constexpr std::array<std::string_view, 9> Names{ "top_left",    "top_middle",    "top_right",
                                                             "left_middle", "center",        "right_middle",
                                                             "bottom_left", "bottom_middle", "bottom_right" };
            const auto it = std::find(Names.begin(), Names.end(), key);
            if (it == Names.end()) return { .5f, .5f };
            const auto index = it - Names.begin();
            return { static_cast<float>(index % 3) * .5f, static_cast<float>(index / 3) * .5f };
        }
        int orientation(std::string_view key, int fallback) {
            if (key == "horizontal") return 0;
            if (key == "vertical") return 1;
            if (key == "none") return -1;
            return fallback;
        }
        std::optional<LayoutAxis> axis(const DefValue& v) {
            if (auto text = v.string()) return parseLayoutAxis(*text);
            if (auto d = std::get_if<double>(v.scalar()); d && std::isfinite(*d)) return LayoutAxis{ .mUnits = *d };
            if (auto i = std::get_if<std::int64_t>(v.scalar())) return LayoutAxis{ .mUnits = static_cast<double>(*i) };
            return {};
        }
    } // namespace
    void LayoutEngine::parse(ControlIndex id) {
        auto& st = this->mSlots[id].mStyle;
        st = {};
        const auto& fields = this->mTree.node(id).mProperties;
        auto get = [&](std::string_view name) {
            auto it = fields.find(name);
            return it == fields.end() ? DefValue{} : it->second;
        };
        auto text = [&](std::string_view name) {
            auto v = get(name);
            return v.string() ? *v.string() : std::string{};
        };
        auto flag = [&](std::string_view name, bool fallback = false) {
            auto v = get(name);
            if (auto b = std::get_if<bool>(v.scalar())) return *b;
            if (auto i = std::get_if<std::int64_t>(v.scalar())) return *i != 0;
            return fallback;
        };
        auto readPair = [&](std::string_view name, LayoutAxis fallback) {
            Pair pair{ fallback, fallback };
            auto v = get(name);
            auto unresolved = [](const DefValue& term) {
                const auto text = term.string();
                return text && !text->empty() && std::string_view("$#@(").find(text->front()) != std::string_view::npos;
            };
            if (!v.isNull() && !v.array()) {
                this->mStats.mMalformedAxes += 2;
                if (unresolved(v))
                    this->mStats.mDeferredAxes += 2;
                else
                    this->mStats.mInvalidPairAxes += 2;
            }
            if (auto a = v.array())
                for (std::size_t n{}; n < std::min(a->size(), pair.size()); ++n) {
                    if (auto term = axis((*a)[n])) {
                        pair[n] = *term;
                        if (term->mDangling) ++this->mStats.mMalformedAxes;
                    } else {
                        ++this->mStats.mMalformedAxes;
                        if (unresolved((*a)[n])) ++this->mStats.mDeferredAxes;
                    }
                }
            return pair;
        };
        auto ints = [&](std::string_view name, int fallback) {
            glm::ivec2 result(fallback);
            auto v = get(name);
            if (name == "grid_dimensions" && !st.mDimensionBinding.empty()) {
                const auto& bag = this->mTree.node(id).mBag;
                const auto it = bag.find(st.mDimensionBinding);
                this->mSlots[id].mBoundDimensions = it == bag.end() ? DefValue{} : it->second;
                if (it != bag.end() && it->second.array()) v = it->second;
            }
            if (auto a = v.array())
                for (int n{}; n < 2 && static_cast<std::size_t>(n) < a->size(); ++n)
                    if (auto i = std::get_if<std::int64_t>((*a)[n].scalar()))
                        result[n] = static_cast<int>(std::clamp<std::int64_t>(*i, -1, static_cast<int>(LayoutLimit)));
            return result;
        };
        const auto type = this->mTree.node(id).mType;
        const bool implicitNatural = type == ControlType::Image || type == ControlType::ImageCycler || type == ControlType::Label
                                     || type == ControlType::LabelCycler || type == ControlType::Grid;
        if (const auto& animated = this->mSlots[id].mAnimatedSize)
            st.mSize = { LayoutAxis{ .mUnits = animated->x }, LayoutAxis{ .mUnits = animated->y } };
        else if (get("size").isNull() && implicitNatural)
            st.mSize = { LayoutAxis{ .mNatural = 1. }, LayoutAxis{ .mNatural = 1. } };
        else
            st.mSize = readPair("size", LayoutAxis{ .mParent = 1. });
        st.mMin = readPair("min_size", LayoutAxis{ .mUnits = -32768. });
        st.mMax = readPair("max_size", LayoutAxis{ .mUnits = 32767. });
        st.mOffset = readPair("offset", {});
        st.mClipOffset = readPair("clip_offset", {});
        st.mFrom = anchor(text("anchor_from"));
        st.mTo = anchor(text("anchor_to"));
        st.mInheritedWidth = flag("inherit_max_sibling_width");
        st.mInheritedHeight = flag("inherit_max_sibling_height");
        const auto fractions = this->mTree.node(id).mBoundAnchorFraction;
        st.mAnchoredOffset = flag("use_anchored_offset") && fractions.has_value();
        if (fractions) this->mSlots[id].mAnchorFraction = *fractions;
        st.mClipChildren = flag("clips_children");
        if (!get("allow_clipping").isNull()) st.mAllowClip = flag("allow_clipping", true);
        if (st.mAnchoredOffset) st.mTo = st.mFrom;
        st.mVisible = flag("visible", true);
        if (type == ControlType::StackPanel) st.mStack = orientation(text("orientation"), 1);
        if (st.mStack >= 0 && (get("size").isNull() || st.mSize[st.mStack].mNatural))
            st.mSize[st.mStack] = LayoutAxis{ .mChildSum = 1. };
        st.mTemplate = !text("grid_item_template").empty();
        if (st.mTemplate) {
            const auto definition = this->mTree.gridTemplateSize(id);
            if (auto pair = definition.array(); pair && pair->size() == 2) {
                for (int a{}; a < 2; ++a)
                    st.mTemplateSize[a] = axis((*pair)[a]).value_or(LayoutAxis{ .mNatural = 1. });
            } else
                st.mTemplateSize = { LayoutAxis{ .mNatural = 1. }, LayoutAxis{ .mNatural = 1. } };
        }
        auto maximum = get("maximum_grid_items");
        if (auto i = std::get_if<std::int64_t>(maximum.scalar()))
            st.mMaximumItems = static_cast<int>(std::clamp<std::int64_t>(*i, 0, 32768));
        st.mChildAnchors = flag("use_child_anchors");
        st.mUsePriority = flag("use_priority");
        st.mIndicator = text("priority_rule") == "show_when_controls_are_hidden";
        auto priority = get("priority");
        if (auto i = std::get_if<std::int64_t>(priority.scalar())) st.mPriority = *i;
        st.mDimensionBinding = text("grid_dimension_binding");
        st.mGrid = ints("grid_dimensions", 1);
        st.mPosition = ints("grid_position", -1);
        st.mGrowth = orientation(text("grid_rescaling_type"), -1);
        st.mFill = st.mGrowth >= 0 ? st.mGrowth : orientation(text("grid_fill_direction"), -1);
        st.mViewport = text("scroll_view_port");
        st.mContent = text("scroll_content");
        auto& slot = this->mSlots[id];
        slot.mNeedsNatural = false;
        for (const Pair* pair : { &st.mSize, &st.mMin, &st.mMax, &st.mOffset, &st.mClipOffset })
            for (const auto& term : *pair)
                if (term.mNatural) slot.mNeedsNatural = true;
        if (!slot.mNeedsNatural) {
            slot.mResult.mNaturalUnavailable = false;
            slot.mRetryAsset = false;
        }
        ++this->mStats.mParsed;
    }
} // namespace perlin::ui::engine::json
