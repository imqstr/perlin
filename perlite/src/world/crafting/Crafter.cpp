#include "world/crafting/Crafter.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include <algorithm>
#include <functional>
#include <string>

namespace perlin::server {
    std::optional<CrafterMatch> MatchCrafter(std::span<const ItemStack> grid) {
        if (grid.size() != 9)
            return std::nullopt;
        std::array<std::string, 9> names;
        std::vector<int> occupied;
        for (int i = 0; i < 9; ++i)
            if (!grid[i].Empty()) {
                const auto* item = BlockCatalog::Instance().ItemById(grid[i].networkId);
                if (!item)
                    return std::nullopt;
                names[i] = item->name;
                occupied.push_back(i);
            }
        if (occupied.empty())
            return std::nullopt;
        const auto matches = [&](const RecipeIngredient& in, int i) {
            return !grid[i].Empty() && in.count > 0 && grid[i].count >= in.count &&
                   Recipes::Matches(in, names[i], grid[i].meta);
        };
        std::optional<CrafterMatch> best;
        for (const auto& recipe : Recipes::Instance().Crafting()) {
            if (recipe.smithing || recipe.block != "crafting_table" || !recipe.outputId ||
                recipe.outputCount <= 0)
                continue;
            if (best && recipe.priority >= best->recipe->priority)
                continue;
            if (static_cast<size_t>(std::ranges::count_if(recipe.input, [](const auto& i) {
                    return !i.item.empty();
                })) != occupied.size())
                continue;
            CrafterMatch candidate;
            candidate.recipe = &recipe;
            bool ok = false;
            if (recipe.shaped && recipe.width > 0 && recipe.width <= 3 && recipe.height > 0 &&
                recipe.height <= 3 &&
                recipe.input.size() == static_cast<size_t>(recipe.width * recipe.height)) {
                for (int y = 0; y <= 3 - recipe.height && !ok; ++y)
                    for (int x = 0; x <= 3 - recipe.width && !ok; ++x)
                        for (int mirror = 0; mirror < 2 && !ok; ++mirror) {
                            bool good = true;
                            candidate.consume.fill(0);
                            for (int j = 0; j < 9 && good; ++j) {
                                const int gx = j % 3 - x, gy = j / 3 - y;
                                const RecipeIngredient* want = nullptr;
                                if (gx >= 0 && gx < recipe.width && gy >= 0 && gy < recipe.height) {
                                    const auto& in = recipe.input[static_cast<size_t>(
                                        gy * recipe.width + (mirror ? recipe.width - 1 - gx : gx))];
                                    if (!in.item.empty())
                                        want = &in;
                                }
                                if (want) {
                                    good = matches(*want, j);
                                    candidate.consume[j] = want->count;
                                } else
                                    good = grid[j].Empty();
                            }
                            ok = good;
                        }
            } else if (!recipe.shaped && recipe.input.size() == occupied.size()) {
                // A small bipartite matching avoids consuming a broad tag before
                // a more restrictive ingredient. Every occupied slot participates.
                std::array<int, 9> owner;
                owner.fill(-1);
                std::function<bool(int, std::array<bool, 9>&)> assign = [&](int need,
                                                                            std::array<bool, 9>& seen) {
                    for (int slot : occupied)
                        if (!seen[slot] && matches(recipe.input[need], slot)) {
                            seen[slot] = true;
                            if (owner[slot] < 0 || assign(owner[slot], seen)) {
                                owner[slot] = need;
                                return true;
                            }
                        }
                    return false;
                };
                ok = true;
                for (int i = 0; i < static_cast<int>(recipe.input.size()) && ok; ++i) {
                    std::array<bool, 9> seen{};
                    ok = assign(i, seen);
                }
                if (ok)
                    for (int slot : occupied)
                        candidate.consume[slot] = recipe.input[owner[slot]].count;
            }
            if (ok)
                best = candidate;
        }
        return best;
    }
}
