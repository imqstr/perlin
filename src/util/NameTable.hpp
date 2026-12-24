#pragma once
#include <algorithm>
#include <functional>
#include <span>
#include <string_view>

namespace perlin {
    template <class T> struct NameRow {
        std::string_view name;
        T value;
    };

    template <class T> constexpr bool strictlySorted(std::span<const NameRow<T>> rows) {
        return std::ranges::adjacent_find(rows, std::ranges::greater_equal{}, &NameRow<T>::name) ==
               rows.end();
    }

    template <class T>
    constexpr const T* findByName(std::span<const NameRow<T>> rows, std::string_view name) {
        const auto row = std::ranges::lower_bound(rows, name, {}, &NameRow<T>::name);
        return row != rows.end() && row->name == name ? &row->value : nullptr;
    }

    // The longest ending wins: "oak_chest_boat" tries "chest_boat" before "boat".
    template <class T>
    constexpr const T* findByEnding(std::span<const NameRow<T>> rows, std::string_view name) {
        for (size_t at = name.find_first_of(":_"); at != std::string_view::npos;
             at = name.find_first_of(":_", at + 1)) {
            if (const T* value = findByName(rows, name.substr(at + 1))) {
                return value;
            }
        }
        return nullptr;
    }
}
