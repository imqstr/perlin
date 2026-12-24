#pragma once
#include <string>

namespace perlin {
    // A stack inside another item, such as a shulker box.
    struct StoredItem {
        std::string name;
        int aux = 0;
        int count = 0;
        std::string customName;
        bool operator==(const StoredItem&) const = default;
    };
}
