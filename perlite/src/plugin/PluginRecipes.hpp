#pragma once
#include "plugin/PluginApi.hpp"
#include "world/crafting/Recipes.hpp"

#include <map>
#include <string>
#include <utility>

namespace perlin::server {
    // The recipes that plugins added to the server's own.
    class PluginRecipes {
    public:
        PluginRecipes() = default;
        PluginRecipes(const PluginRecipes&) = delete;
        PluginRecipes& operator=(const PluginRecipes&) = delete;
        ~PluginRecipes() {
            Clear();
        }

        // The recipe's network number, or 0 when it does not fit in.
        uint32_t Add(const std::string& plugin, const abi::ServerRecipeSpec& spec, CraftRecipe recipe) {
            const uint32_t id = Recipes::Instance().RegisterPluginRecipe(this, std::move(recipe));
            if (id)
                recipes.emplace(spec.id, std::pair{plugin, spec});
            return id;
        }
        bool Remove(const std::string& id) {
            return Recipes::Instance().RemovePluginRecipe(this, id) && recipes.erase(id) > 0;
        }
        void Clear() {
            Recipes::Instance().ClearPluginRecipes(this);
            recipes.clear();
        }
        // By id: the plugin and what it asked for.
        const std::map<std::string, std::pair<std::string, abi::ServerRecipeSpec>>& All() const {
            return recipes;
        }

    private:
        std::map<std::string, std::pair<std::string, abi::ServerRecipeSpec>> recipes;
    };
}
