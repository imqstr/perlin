#include "world/level/structure/Blueprint.hpp"

#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <tuple>

namespace perlin::server::structure {
    void Box::Encapsulate(const Box& o) {
        x0 = std::min(x0, o.x0);
        y0 = std::min(y0, o.y0);
        z0 = std::min(z0, o.z0);
        x1 = std::max(x1, o.x1);
        y1 = std::max(y1, o.y1);
        z1 = std::max(z1, o.z1);
    }

    std::pair<int, int> Turned(int turns, int x, int z) {
        switch (turns & 3) {
        case 1:
            return {-z, x};
        case 2:
            return {-x, -z};
        case 3:
            return {z, -x};
        default:
            return {x, z};
        }
    }

    Blueprint::Blueprint(std::string_view pieceName, int sx, int sy, int sz)
        : name(pieceName), sizeX(sx), sizeY(sy), sizeZ(sz), cells(static_cast<size_t>(sx * sy * sz)) {}

    void Blueprint::Set(int x, int y, int z, std::string_view state) {
        if (!Contains(x, y, z)) {
            return;
        }
        const auto known = std::ranges::find(states, state);
        const size_t index = static_cast<size_t>(known - states.begin());
        if (known == states.end()) {
            states.emplace_back(state);
        }
        cells[Index(x, y, z)] = static_cast<uint8_t>(index + 1);
        std::erase_if(chests, [&](const Extra& chest) {
            return chest.x == x && chest.y == y && chest.z == z;
        });
    }

    void Blueprint::Fill(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view state) {
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
            for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y) {
                for (int z = std::min(z0, z1); z <= std::max(z0, z1); ++z) {
                    Set(x, y, z, state);
                }
            }
        }
    }

    void Blueprint::Hollow(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view wall,
                           std::string_view inside) {
        for (int x = x0; x <= x1; ++x) {
            for (int y = y0; y <= y1; ++y) {
                for (int z = z0; z <= z1; ++z) {
                    const bool edge = x == x0 || x == x1 || y == y0 || y == y1 || z == z0 || z == z1;
                    if (edge) {
                        Set(x, y, z, wall);
                    } else if (!inside.empty()) {
                        Set(x, y, z, inside);
                    }
                }
            }
        }
    }

    void Blueprint::Chest(int x, int y, int z, std::string_view facing, std::string_view lootTable) {
        if (!Contains(x, y, z)) {
            return;
        }
        Set(x, y, z, "chest[minecraft:cardinal_direction=" + std::string(facing) + "]");
        chests.push_back({x, y, z, lootTable});
    }

    void Blueprint::Mob(int x, int y, int z, std::string_view id) {
        if (Contains(x, y, z)) {
            mobs.push_back({x, y, z, id});
        }
    }

    void Blueprint::Support(int x, int z) {
        if (Contains(x, 0, z)) {
            supports.emplace_back(x, z);
        }
    }

    std::vector<Blueprint::Extra> Blueprint::Chests() const {
        auto sorted = chests;
        std::ranges::sort(sorted, {}, [](const Extra& e) {
            return std::tuple(e.y, e.x, e.z);
        });
        return sorted;
    }

    namespace {
        // The names of the four directions, clockwise from north, as the values of a property.
        struct Directional {
            std::string_view property;
            std::array<std::string_view, 4> values;
        };
        constexpr std::array<std::string_view, 4> kNames = {"north", "east", "south", "west"};
        constexpr Directional kDirectional[] = {{"minecraft:cardinal_direction", kNames},
                                                {"lever_direction", kNames},
                                                {"facing_direction", {"2", "5", "3", "4"}},
                                                {"weirdo_direction", {"3", "0", "2", "1"}}};

        std::string TurnState(const std::string& state, int turns, bool mirrorZ) {
            const size_t open = state.find('['), equals = state.find('=');
            if (open == std::string::npos) {
                return state;
            }
            const std::string_view text = state;
            const auto property = std::ranges::find(kDirectional, text.substr(open + 1, equals - open - 1),
                                                    &Directional::property);
            if (property == std::end(kDirectional)) {
                return state;
            }
            const auto value =
                std::ranges::find(property->values, text.substr(equals + 1, text.size() - equals - 2));
            if (value == property->values.end()) {
                return state;
            }
            auto direction = static_cast<size_t>(value - property->values.begin());
            if (mirrorZ && direction % 2 == 0) {
                direction = 2 - direction;
            }
            direction = (direction + static_cast<size_t>(turns)) % 4;
            return state.substr(0, equals + 1) + std::string(property->values[direction]) + "]";
        }
    }

    std::vector<uint16_t> Blueprint::Blocks(int turns, bool mirrorZ) const {
        std::vector<uint16_t> blocks;
        for (const std::string& state : states) {
            blocks.push_back(BlockCatalog::Instance().Resolve(TurnState(state, turns, mirrorZ)));
        }
        return blocks;
    }
}
