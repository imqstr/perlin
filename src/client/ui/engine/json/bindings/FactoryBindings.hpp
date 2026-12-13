#pragma once
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json {
    class FactoryBindings {
    public:
        void update(ControlTree& tree, IScreenLogic& logic);

    private:
        struct Selection {
            std::string mValue{};
            ControlIndex mChild{ NoControl };
            std::uint64_t mIdentity{};
        };
        std::vector<std::pair<ControlIndex, std::uint64_t>> mOwners{};
        std::map<std::uint64_t, Selection> mSelections{};
        std::uint64_t mGeneration{};
        bool mPrepared{};
    };
} // namespace perlin::ui::engine::json
