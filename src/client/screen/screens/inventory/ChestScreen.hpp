#pragma once
#include "client/systems/model/HudState.hpp"
#include "client/screen/screens/inventory/InventoryView.hpp"
#include "client/ui/JsonUi.hpp"
#include "client/ui/SceneEmit.hpp"
#include "client/ui/UiLayout.hpp"
#include "client/ui/UiAnimation.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace perlin::ui {
    class UiAssets;

    class ChestUi {
    public:
        explicit ChestUi(UiAssets& assets);
        ~ChestUi();
        void Reset();
        void ResetInteraction();
        bool SelectTab(std::string_view command);
        void Scroll(float delta);
        bool ScrollPointer(float x, float y, bool pressed, bool down);
        unsigned InteractionRevision() const;
        void Warm(const std::vector<std::string>& packDirs);
        // Lays out one common chest per call before it is needed. The first layout of a pack's
        // screen is several times slower than updating it.
        void Prewarm(int guiW, int guiH);
        bool Ready() const {
            return state.load() == 2;
        }
        std::string_view PointerAction(const std::string& command, bool secondary);
        bool NeedsAnimationFrame(float x, float y) const {
            return emitter.PointerMoved(x, y) || animations.NeedsFrame();
        }
        bool CanBuild(std::string_view screen) const;
        bool Build(const InventoryView& view, const std::string& screen, int guiW, int guiH, SceneDoc& doc,
                   float (&panel)[4]);
        const std::string& Problem() const {
            return problem;
        }

    private:
        // A container layout with everything needed to show it again.
        struct Layout {
            std::string key;
            std::unique_ptr<Node> tree;
            EvaluationCache cache;
            AnimHost animations;
        };
        void DropLayouts();
        void SelectLayout(const std::string& screen, const std::string& title);
        const LNode* Evaluate(const InventoryView& view, const std::string& screen, int guiW, int guiH);

        UiAssets& assets;
        UiLibrary library;
        std::map<std::string, std::unique_ptr<Node>> trees;
        std::unique_ptr<Node> contextualTree;
        std::string contextualKey;
        SceneEmitter emitter;
        ContainerAnimations animations;
        UiServices services;
        EvaluationCache evalCache;
        std::vector<Layout> recentLayouts;
        size_t prewarmed = 0;
        HudState hudState;
        const InventoryView* current = nullptr;
        std::string problem, key;
        std::set<std::string> dumped;
        std::unordered_set<std::string> overriddenNamespaces;
        std::unordered_map<std::string, int> radioSelection;
        float scroll = 0;
        JsonScrollDrag scrollDrag;
        unsigned interactionRevision = 0;
        std::thread worker;
        std::atomic<int> state{0};
    };

    std::string ChestScreenName(const std::string& titleKey, int rows);
}
