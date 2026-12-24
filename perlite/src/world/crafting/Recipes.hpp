#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <set>

namespace perlin::server {

    struct RecipeIngredient {
        std::string item;
        int count = 1;
        int metadata = -1; // wildcard unless specified by the behavior pack
    };

    struct RecipeOutput {
        int16_t itemId = 0;
        int count = 1;
        int metadata = 0;
    };

    struct CraftRecipe {
        uint32_t netId = 0;
        std::string identifier;
        int priority = 0;
        bool shaped = false;
        int width = 0, height = 0;
        std::vector<RecipeIngredient> input;
        std::string output;
        int16_t outputId = 0;
        int outputCount = 1;
        int outputData = 0;
        std::vector<RecipeOutput> byproducts;
        std::string block = "crafting_table"; // the station: crafting_table, stonecutter, smithing_table
        bool smithing = false;
        bool dyesBox = false; // the result is the shulker box that went in, in another colour
        bool trim =
            false; // an armour trim: the result is the base with the trim of the template and material                // input is template, base, addition; the base's data carries over
    };

    struct SmeltRecipe {
        bool furnace = false, blast = false, smoker = false, campfire = false;
        std::string input;
        std::string output;
        int16_t outputId = 0;
        int outputCount = 1;
        int inputData = -1, outputData = 0;
    };

    class Recipes {
    public:
        static Recipes& Instance();
        void Load();
        // The vanilla behavior pack whose recipes folder adds the station recipes (read by Load).
        void SetPackDir(const std::string& dir) {
            packDir = dir;
        }
        const CraftRecipe* ByNetId(uint32_t id) const;
        const SmeltRecipe* Smelt(std::string_view item, int station, int metadata = 0) const;
        const std::vector<CraftRecipe>& Crafting() const {
            return crafting;
        }
        const std::vector<uint8_t>& CraftingDataBody() const {
            return body;
        }
        uint32_t RegisterPluginRecipe(const void* owner, CraftRecipe recipe);
        bool RemovePluginRecipe(const void* owner, const std::string& identifier);
        void ClearPluginRecipes(const void* owner);
        static bool Matches(std::string_view ingredient, std::string_view item);
        static bool Matches(const RecipeIngredient& ingredient, std::string_view item, int metadata);
        static int FuelTicks(std::string_view item);

    private:
        bool loaded = false;
        const void* pluginOwner = nullptr;
        std::set<std::string> pluginRecipeIds;
        uint32_t nextRecipeId = 1;
        void RebuildBody();
        std::string packDir;
        void LoadPackRecipes();
        void AddBoxDyeing();
        std::vector<CraftRecipe> crafting;
        std::vector<SmeltRecipe> smelting;
        std::vector<uint8_t> body;
    };
}
