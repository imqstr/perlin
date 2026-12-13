#pragma once
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include <cstddef>
#include <optional>
#include <string_view>
namespace perlin::ui::engine::json {
    struct EditChildren {
        ControlIndex mText{ NoControl };
        ControlIndex mPlaceholder{ NoControl };
    };
    struct EditProjection {
        ControlIndex mOwner{ NoControl };
        std::string_view mDisplay{};
        std::size_t mCaret{};
        std::size_t mAnchor{};
        bool mSelected{};
        bool mPlaceholder{};
    };
    EditChildren editChildren(const ControlTree& tree, ControlIndex edit);
    std::optional<EditProjection> editProjection(const ControlTree& tree, ControlIndex label);
} // namespace perlin::ui::engine::json
