#pragma once
#include "client/screen/screens/inventory/InventoryView.hpp"

#include <chrono>
#include <optional>
#include <vector>

namespace perlin {
    class GameSession;
}

namespace perlin::ui {
    inline constexpr int kBookShift = 77; // how far the panel moves to make room for the book

    // The list of recipes next to a crafting grid.
    class RecipeBook {
    public:
        using TimePoint = std::chrono::steady_clock::time_point;

        bool open = false;
        bool onlyCraftable = false;

        // The list is read again at the next refresh.
        void Expire() {
            refreshed = {};
        }
        void TurnToFirstPage() {
            page = 0;
        }
        bool NeedsRecipes(TimePoint now) const;
        void SetRecipes(std::vector<session::RecipeEntry> recipes, TimePoint now);
        // Puts the current page into the view.
        void Show(InventoryView& view);
        // Whether the control belongs to the book.
        bool Press(ControlRef control, const InventoryView& view, GameSession& live);

    private:
        int page = 0;
        std::vector<session::RecipeEntry> entries;
        TimePoint refreshed;
    };

    void DrawRecipeBook(SceneBuilder& b, const InventoryView& view, int guiW, int top);
    void DrawRecipeBookButton(SceneBuilder& b, glm::ivec2 at);
    // Clicks beside the panel throw the held stack, except in the book's column.
    bool OverRecipeBook(const InventoryView& view, float x, int guiW);
}
