#include "util/Env.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "world/movement/PerlinStatusEffect.hpp"
#include "client/systems/resources/ServerBlocks.hpp"

#include <algorithm>
#include <iterator>
#include <array>
#include <iostream>
#include "util/Log.hpp"
#include "client/systems/multiplayer/bedrock/inventory/Actions.hpp"

namespace perlin {
    using namespace proto;
    using namespace bedrock::actions;
    using inventory::SameRaw;
    using inventory::SameStack;
    namespace {
        bool TagMatches(const std::string& tag, const std::string& full) {
            const std::string t = tag.starts_with("minecraft:") ? tag.substr(10) : tag;
            const std::string n = full.starts_with("minecraft:") ? full.substr(10) : full;
            if (t == "planks")
                return n.ends_with("_planks");
            if (t == "logs" || t == "logs_that_burn" || t.contains("_logs"))
                return n.contains("_log") || n.ends_with("_stem") || n.ends_with("_wood") ||
                       n.ends_with("_hyphae");
            if (t == "coals")
                return n == "coal" || n == "charcoal";
            if (t == "stone_crafting_materials" || t == "stone_tool_materials")
                return n == "cobblestone" || n == "blackstone" || n == "cobbled_deepslate";
            if (t == "soul_fire_base_blocks")
                return n == "soul_sand" || n == "soul_soil";
            if (t == "wool")
                return n.ends_with("_wool");
            if (t == "wooden_slabs")
                return n.ends_with("_slab") && !n.contains("planks") && !n.contains("stone") &&
                       !n.contains("brick");
            std::string base = t;
            if (!base.empty() && base.back() == 's')
                base.pop_back();
            return !base.empty() && n.contains(base.c_str());
        }

    }

    bool bedrock::InventoryState::RecipeIngredientInfo::Matches(const session::ItemStackInfo& item) const {
        if (empty)
            return item.Empty();
        if (item.Empty())
            return false;
        if (name.empty() && !tag.empty())
            return TagMatches(tag, item.name);
        if (name != item.name)
            return false;
        return meta == 0x7fff || meta < 0 || meta == item.aux || item.aux == 0;
    }

    void bedrock::InventoryState::RecomputeOutputLocked() {
        craftedRecipe = -1;
        game.inventory.output = session::ItemStackInfo{};
        extraRaw[inventory::kOutput - inventory::kInventoryCount] = ItemV4{};
        const int side = game.inventoryWindow.workbenchOpen ? 3 : 2;
        const int cells = side * side;
        const auto cell = [&](int i) -> const session::ItemStackInfo& {
            return game.inventoryWindow.workbenchOpen ? game.inventory.work[i] : game.inventory.craft[i];
        };
        int filled = 0;
        int left = side, top = side, right = -1, bottom = -1;
        for (int i = 0; i < cells; ++i) {
            if (cell(i).Empty())
                continue;
            ++filled;
            left = std::min(left, i % side);
            right = std::max(right, i % side);
            top = std::min(top, i / side);
            bottom = std::max(bottom, i / side);
        }
        if (filled == 0)
            return;

        const auto matchesShape = [&](const RecipeInfo& recipe, bool mirrored) {
            for (int y = 0; y < recipe.h; ++y) {
                for (int x = 0; x < recipe.w; ++x) {
                    const int column = mirrored ? recipe.w - 1 - x : x;
                    const size_t index = static_cast<size_t>(y * recipe.w + column);
                    if (index >= recipe.in.size())
                        return false;
                    if (!recipe.in[index].Matches(cell((top + y) * side + (left + x))))
                        return false;
                }
            }
            return true;
        };

        // A tag and an exact item can both match the same cell. Backtrack
        // when an earlier choice leaves no match for a later ingredient.
        const auto matchesShapeless = [&](const RecipeInfo& recipe) {
            std::vector<const RecipeIngredientInfo*> ingredients;
            for (const auto& ingredient : recipe.in)
                if (!ingredient.empty)
                    ingredients.push_back(&ingredient);
            if (static_cast<int>(ingredients.size()) != filled)
                return false;
            std::array<bool, 9> used{};
            std::function<bool(size_t)> place = [&](size_t index) {
                if (index == ingredients.size())
                    return true;
                for (int i = 0; i < cells; ++i) {
                    auto& taken = used[static_cast<size_t>(i)];
                    if (taken || cell(i).Empty() || !ingredients[index]->Matches(cell(i)))
                        continue;
                    taken = true;
                    if (place(index + 1))
                        return true;
                    taken = false;
                }
                return false;
            };
            return place(0);
        };

        for (size_t ri = 0; ri < recipes.size(); ++ri) {
            const RecipeInfo& r = recipes[ri];
            if (r.shaped) {
                if (r.w > side || r.h > side || right - left + 1 != r.w || bottom - top + 1 != r.h)
                    continue;
                if (!matchesShape(r, false) && !matchesShape(r, true))
                    continue;
            } else if (!matchesShapeless(r)) {
                continue;
            }
            craftedRecipe = static_cast<int>(ri);
            game.inventory.output = r.outInfo;
            extraRaw[inventory::kOutput - inventory::kInventoryCount] = r.out;
            return;
        }
    }

    bool bedrock::InventoryState::RecipeBookUsesUnlocks() const {
        const session::WorldSettings settings = game.worldState.Settings();
        const int rawMode = game.playerState.gameType.load();
        const auto mode = static_cast<GameMode>(
            rawMode == static_cast<int>(GameMode::Fallback) ? settings.worldGameMode : rawMode);
        const auto rule = settings.rules.find("recipesunlock");
        return mode != GameMode::Creative && mode != GameMode::Spectator &&
               (rule == settings.rules.end() || rule->second != 0);
    }

    bool bedrock::InventoryState::RecipeOutputUnlockedLocked(const RecipeInfo& recipe) const {
        return std::ranges::any_of(recipes, [&](const RecipeInfo& candidate) {
            return candidate.outInfo.name == recipe.outInfo.name &&
                   candidate.outInfo.aux == recipe.outInfo.aux &&
                   candidate.outInfo.blockRuntimeId == recipe.outInfo.blockRuntimeId &&
                   candidate.outInfo.count == recipe.outInfo.count &&
                   recipeUnlocks.Allows(candidate.id, candidate.alwaysUnlocked);
        });
    }

    void bedrock::InventoryState::FillRecipe(int index) {
        const bool filterLocked = RecipeBookUsesUnlocks();
        bool big;
        RecipeInfo recipe;
        {
            std::lock_guard lock(game.statusMutex);
            if (index < 0 || index >= static_cast<int>(recipes.size()))
                return;
            recipe = recipes[static_cast<size_t>(index)];
            if (filterLocked && !RecipeOutputUnlockedLocked(recipe))
                return;
            big = game.inventoryWindow.workbenchOpen;
        }
        const int side = big ? 3 : 2;
        for (int c = 0; c < side * side; c++) {
            const int addr = big ? inventory::kWork0 + c : inventory::kCraft0 + c;
            Enqueue([this, addr](ItemStackRequest& r) {
                InventoryMover mover{*this, r};
                if (InfoLocked(addr).Empty())
                    return false;
                const bool ok = mover.QuickMove(addr, {{0, 8}, {9, 35}});
                RecomputeOutputLocked();
                return ok;
            });
        }
        const int width = recipe.shaped ? recipe.w : side;
        for (size_t k = 0; k < recipe.in.size(); k++) {
            const auto& src = recipe.in[k];
            if (src.empty)
                continue;
            const int cx = static_cast<int>(k) % width;
            const int cy = static_cast<int>(k) / width;
            const int addr = big ? inventory::kWork0 + cy * side + cx : inventory::kCraft0 + cy * side + cx;
            Enqueue([this, src, addr](ItemStackRequest& r) {
                InventoryMover mover{*this, r};
                for (int i = 0; i < inventory::kInventoryCount; i++) {
                    const session::ItemStackInfo& it = InfoLocked(i);
                    if (it.Empty() || !src.Matches(it))
                        continue;
                    mover.Move(i, addr, 1);
                    RecomputeOutputLocked();
                    return true;
                }
                return false;
            });
        }
    }
}
