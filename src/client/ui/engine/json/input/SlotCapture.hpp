#pragma once
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
namespace perlin::ui::engine::json {
    struct SlotCapture {
        ControlIndex mRow{ NoControl };
        std::uint64_t mIdentity{};
        std::int32_t mIndex{ -1 };
        std::string mCollection{};
        std::uint64_t mAddressVersion{};
        std::unordered_map<std::uint32_t, DefValue> mPressFields{};
        static bool reservedField(std::string_view name, std::uint32_t hash);
        static std::optional<SlotCapture> press(const ControlTree& tree, ControlIndex hit);
        [[nodiscard]] std::optional<PropertyBag> release(const ControlTree& tree, ControlIndex source, ControlIndex hit) const;
    };
} // namespace perlin::ui::engine::json
