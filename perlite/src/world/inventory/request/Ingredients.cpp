#include "world/container/ContainerKind.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/inventory/request/Actions.hpp"

#include <algorithm>
#include <functional>

namespace perlin::server::stackrequest {
    namespace {
        using Used = StackWork::Used;

        struct Grid {
            int first, side;

            explicit Grid(int openKind)
                : first(openKind == container::Workbench ? 32 : 28),
                  side(openKind == container::Workbench ? 3 : 2) {}
            int End() const {
                return first + side * side;
            }
            bool Has(const Used& used) const {
                return used.type == Slot::CraftingInput && used.slot >= first && used.slot < End();
            }
        };

        // A station takes exactly what it asked for, and nothing else.
        bool ExactlyRequired(const StackWork& work) {
            const auto same = [](const Used& one, const Used& other) {
                return one.type == other.type && one.slot == other.slot && one.item.Same(other.item);
            };
            for (const Used& want : work.required) {
                int total = 0;
                for (const Used& got : work.consumed)
                    total += same(want, got) ? got.count : 0;
                if (total != want.count)
                    return false;
            }
            return std::ranges::all_of(work.consumed, [&](const Used& got) {
                return std::ranges::any_of(work.required, [&](const Used& want) {
                    return same(want, got);
                });
            });
        }

        // Whether the slots belong to the place where the recipe is made.
        bool FromTheRightSlots(const StackWork& work, const Grid& grid) {
            const std::string& block = work.recipe->block;
            return std::ranges::all_of(work.consumed, [&](const Used& got) {
                if (block == "stonecutter")
                    return got.type == Slot::StonecutterInput;
                if (block == "cartography_table")
                    return got.type == Slot::CartographyInput || got.type == Slot::CartographyAdditional;
                if (block != "crafting_table" || grid.Has(got))
                    return true;
                return work.automatic && (got.type == Slot::HotbarAndInventory || got.type == Slot::Hotbar ||
                                          got.type == Slot::Inventory);
            });
        }

        // The recipe with its corner at a place of the grid, as it is or mirrored.
        bool ShapeAt(const StackWork& work, const Grid& grid, int left, int top, bool mirrored) {
            const CraftRecipe& recipe = *work.recipe;
            for (int cell = 0; cell < grid.side * grid.side; ++cell) {
                const int slot = grid.first + cell;
                const int x = cell % grid.side - left, y = cell / grid.side - top;
                const RecipeIngredient* want = nullptr;
                if (x >= 0 && x < recipe.width && y >= 0 && y < recipe.height)
                    want = &recipe.input[static_cast<size_t>(y * recipe.width +
                                                             (mirrored ? recipe.width - 1 - x : x))];
                if (want && want->item.empty())
                    want = nullptr;
                int total = 0;
                for (const Used& got : work.consumed) {
                    if (got.slot != slot)
                        continue;
                    if (!want || !Matches(*want, got.item))
                        return false;
                    total += got.count;
                }
                const ItemStack& before = work.gridBefore[static_cast<size_t>(slot)];
                if (want ? !Matches(*want, before) || total != want->count * work.times : !before.Empty())
                    return false;
            }
            return true;
        }

        bool HasShape(const StackWork& work, const Grid& grid) {
            for (int top = 0; top <= grid.side - work.recipe->height; ++top)
                for (int left = 0; left <= grid.side - work.recipe->width; ++left)
                    if (ShapeAt(work, grid, left, top, false) || ShapeAt(work, grid, left, top, true))
                        return true;
            return false;
        }

        std::vector<const RecipeIngredient*> Needed(const CraftRecipe& recipe) {
            std::vector<const RecipeIngredient*> out;
            for (const RecipeIngredient& in : recipe.input)
                if (!in.item.empty())
                    out.push_back(&in);
            return out;
        }

        // A recipe without a shape: one slot of the grid for each ingredient. Tags can overlap, so an
        // ingredient may push another one on to a different slot.
        bool FillsSlots(const StackWork& work, const Grid& grid) {
            const auto need = Needed(*work.recipe);
            std::vector<int> occupied;
            for (int slot = grid.first; slot < grid.End(); ++slot)
                if (!work.gridBefore[static_cast<size_t>(slot)].Empty())
                    occupied.push_back(slot);
            if (need.size() != occupied.size())
                return false;
            std::array<int, 54> taken{};
            for (const Used& got : work.consumed) {
                const auto slot = static_cast<size_t>(got.slot);
                if (!grid.Has(got) || !got.item.Same(work.gridBefore[slot]))
                    return false;
                taken[slot] += got.count;
            }
            std::vector<int> owner(occupied.size(), -1);
            const std::function<bool(int, std::vector<bool>&)> assign = [&](int ingredient,
                                                                            std::vector<bool>& seen) {
                const RecipeIngredient& in = *need[static_cast<size_t>(ingredient)];
                for (size_t i = 0; i < occupied.size(); ++i) {
                    const auto slot = static_cast<size_t>(occupied[i]);
                    if (seen[i] || taken[slot] != in.count * work.times ||
                        !Matches(in, work.gridBefore[slot]))
                        continue;
                    seen[i] = true;
                    if (owner[i] < 0 || assign(owner[i], seen)) {
                        owner[i] = ingredient;
                        return true;
                    }
                }
                return false;
            };
            for (size_t i = 0; i < need.size(); ++i) {
                std::vector<bool> seen(occupied.size());
                if (!assign(static_cast<int>(i), seen))
                    return false;
            }
            return true;
        }

        // Any stacks whose counts together pay for the recipe: a small flow from the ingredients to the
        // consumed items, because the tags of two ingredients can overlap.
        bool CoversCounts(const StackWork& work) {
            const auto need = Needed(*work.recipe);
            int totalNeed = 0, totalGot = 0;
            for (const RecipeIngredient* in : need)
                totalNeed += in->count * work.times;
            for (const Used& got : work.consumed)
                totalGot += got.count;
            if (totalNeed != totalGot || totalNeed > 4096)
                return false;
            const int n = static_cast<int>(need.size());
            // Combine consumed actions with the same item to bound the graph.
            std::vector<Used> groups;
            for (const Used& got : work.consumed) {
                auto it = std::ranges::find_if(groups, [&](const Used& v) {
                    return v.item.Same(got.item);
                });
                if (it == groups.end())
                    groups.push_back(got);
                else
                    it->count += got.count;
            }
            if (groups.size() > 128)
                return false;
            const int g = static_cast<int>(groups.size()), sink = n + g + 1, nodes = sink + 1;
            std::vector<std::vector<int>> cap(nodes, std::vector<int>(nodes));
            for (int i = 0; i < n; ++i) {
                cap[0][i + 1] = need[i]->count * work.times;
                for (int j = 0; j < g; ++j)
                    if (Matches(*need[i], groups[j].item))
                        cap[i + 1][n + j + 1] = totalNeed;
            }
            for (int j = 0; j < g; ++j)
                cap[n + j + 1][sink] = groups[j].count;
            int flow = 0;
            while (flow < totalNeed) {
                std::vector<int> parent(nodes, -1), queue{0};
                parent[0] = 0;
                for (size_t i = 0; i < queue.size() && parent[sink] < 0; ++i)
                    for (int v = 1; v < nodes; ++v)
                        if (parent[v] < 0 && cap[queue[i]][v] > 0) {
                            parent[v] = queue[i];
                            queue.push_back(v);
                        }
                if (parent[sink] < 0)
                    return false;
                int amount = totalNeed - flow;
                for (int v = sink; v != 0; v = parent[v])
                    amount = std::min(amount, cap[parent[v]][v]);
                for (int v = sink; v != 0; v = parent[v]) {
                    cap[parent[v]][v] -= amount;
                    cap[v][parent[v]] += amount;
                }
                flow += amount;
            }
            return true;
        }
    }

    bool PaidFor(const StackWork& work) {
        if (work.offered)
            return ExactlyRequired(work);
        if (!work.recipe)
            return work.consumed.empty();
        const Grid grid(work.inventory.containerKind);
        if (!FromTheRightSlots(work, grid))
            return false;
        if (work.automatic || work.recipe->block != "crafting_table")
            return CoversCounts(work);
        return work.recipe->shaped ? HasShape(work, grid) : FillsSlots(work, grid);
    }
}
