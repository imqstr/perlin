#pragma once

#include "protocol/Types.hpp"

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::recipes {
    class Unlocks {
    public:
        void Clear() {
            present = false;
            ids.clear();
        }

        template <class Known>
        void Apply(uint32_t action, const std::vector<std::string>& names, Known known) {
            using UnlockType = proto::UnlockedRecipesPacketUnlockType;
            if (action > static_cast<uint32_t>(UnlockType::RemoveAllUnlocked))
                return;
            present = true;
            switch (static_cast<UnlockType>(action)) {
            case UnlockType::Empty:
                break;
            case UnlockType::InitiallyUnlocked:
            case UnlockType::NewlyUnlocked:
                for (const auto& name : names)
                    if (known(name))
                        ids.insert(name);
                break;
            case UnlockType::RemoveUnlocked:
                for (const auto& name : names)
                    ids.erase(name);
                break;
            case UnlockType::RemoveAllUnlocked:
                ids.clear();
                break;
            }
        }

        bool Allows(std::string_view id, bool alwaysUnlocked) const {
            return !present || alwaysUnlocked || ids.contains(id);
        }

    private:
        bool present = false;
        std::set<std::string, std::less<>> ids;
    };
}
