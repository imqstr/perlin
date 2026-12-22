#include "client/ui/SceneKit.hpp"
#include "client/screen/screens/inventory/InventoryBindings.hpp"
#include "client/screen/screens/inventory/ChestScreen.hpp"
#include "util/Resources.hpp"
#include "client/ui/AssetServices.hpp"
#include "client/systems/i18n/Lang.hpp"

#include "client/systems/resources/TexturePack.hpp"
#include "client/ui/Hud.hpp"
#include "client/ui/FormInteraction.hpp"
#include "client/ui/HudData.hpp"
#include "client/ui/HudRenderers.hpp"
#include "client/ui/ItemTooltip.hpp"
#include "client/systems/text/McFont.hpp"
#include "client/ui/TenFont.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "util/Paths.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <functional>
#include <iterator>
#include "util/Log.hpp"
#include "util/FileIo.hpp"

namespace perlin::ui {
    namespace {
        const char* const kScreens[] = {"small_chest_screen", "large_chest_screen", "ender_chest_screen",
                                        "barrel_screen", "shulker_box_screen"};

        bool ContainerItems(const std::string& collection) {
            return collection == "container_items" || collection == "virtual_container_items";
        }

        int FurnaceSlot(std::string_view collection) {
            if (collection.ends_with("_ingredient_items"))
                return 0;
            if (collection.ends_with("_fuel_items"))
                return 1;
            if (collection.ends_with("_output_items") && collection != "crafting_output_items")
                return 2;
            return -1;
        }

        const HudItem* SlotItem(const InventoryView& v, const std::string& collection, int index) {
            if (index < 0)
                return nullptr;
            if (ContainerItems(collection) && v.horse)
                return index < v.horseChest ? &v.horseItems[static_cast<size_t>(index + 2)] : nullptr;
            if (ContainerItems(collection))
                return index < v.chestSlotCount && static_cast<size_t>(index) < v.chestItems.size()
                           ? &v.chestItems[static_cast<size_t>(index)]
                           : nullptr;
            if (collection == "inventory_items")
                return index < 27 ? &v.slots[static_cast<size_t>(9 + index)] : nullptr;
            if (collection == "hotbar_items")
                return index < 9 ? &v.slots[static_cast<size_t>(index)] : nullptr;
            if (collection == "armor_items")
                return index < 4 ? &v.armor[static_cast<size_t>(index)] : nullptr;
            if (collection == "offhand_items")
                return index == 0 ? &v.offhand : nullptr;
            if (collection == "combined_hotbar_and_inventory_items")
                return index < 36 ? &v.slots[static_cast<size_t>(index)] : nullptr;
            if (collection == "crafting_input_items")
                return v.workbench ? (index < 9 ? &v.work[static_cast<size_t>(index)] : nullptr)
                                   : (index < 4 ? &v.craft[static_cast<size_t>(index)] : nullptr);
            if (collection == "crafting_output_items")
                return index == 0 ? &v.output : nullptr;
            if (collection == "horse_equip_items")
                return index < 2 ? &v.horseItems[static_cast<size_t>(index)] : nullptr;
            if (v.furnace >= 0)
                if (const int slot = FurnaceSlot(collection); slot >= 0)
                    return &v.chestItems[static_cast<size_t>(slot)];
            return nullptr;
        }

        std::string SlotName(const InventoryView& view, const std::string& collection, int index) {
            if (index < 0)
                return {};
            if (ContainerItems(collection) && view.horse)
                return "h" + std::to_string(index + 2);
            if (ContainerItems(collection))
                return "k" + std::to_string(index);
            if (collection == "inventory_items")
                return "s" + std::to_string(9 + index);
            if (collection == "hotbar_items")
                return "s" + std::to_string(index);
            if (collection == "combined_hotbar_and_inventory_items")
                return "s" + std::to_string(index);
            if (collection == "armor_items")
                return "a" + std::to_string(index);
            if (collection == "offhand_items" && index == 0)
                return "off";
            if (collection == "crafting_input_items")
                return (view.workbench ? "w" : "c") + std::to_string(index);
            if (collection == "crafting_output_items" && index == 0)
                return "co";
            if (collection == "horse_equip_items")
                return "h" + std::to_string(index);
            if (view.furnace >= 0)
                if (const int slot = FurnaceSlot(collection); slot >= 0)
                    return "k" + std::to_string(slot);
            return {};
        }

        class ChestData final : public UiData {
        public:
            ChestData(const InventoryView& view, UiAssets& assets) : v(view), assets(assets) {}

            bool Global(const std::string& name, json::Value& out) const override {
                if (ShowSlotHover(name)) {
                    out = json::Value(true);
                    return true;
                }
                if (SupportsCraftingBook(v)) {
                    const auto layout = v.bookOpen ? InventoryLayout::RecipeBook : InventoryLayout::Survival;
                    if (const auto flag = InventoryLayoutFlag(name, layout)) {
                        out = json::Value(*flag);
                        return true;
                    }
                }
                if (name == "#furnace_arrow_ratio" || name == "#furnace_flame_ratio") {
                    out = json::Value(static_cast<double>(name == "#furnace_arrow_ratio" ? v.cook : v.burn));
                    return true;
                }
                return false;
            }

            int CollectionSize(const std::string& collection) const override {
                if (ContainerItems(collection) && v.horse)
                    return v.horseChest;
                if (ContainerItems(collection))
                    return std::min(v.chestSlotCount, static_cast<int>(v.chestItems.size()));
                if (collection == "inventory_items")
                    return 27;
                if (collection == "hotbar_items")
                    return 9;
                if (collection == "combined_hotbar_and_inventory_items")
                    return 36;
                if (collection == "armor_items")
                    return 4;
                if (collection == "offhand_items")
                    return 1;
                if (collection == "crafting_input_items")
                    return v.workbench ? 9 : 4;
                if (collection == "horse_equip_items")
                    return 2;
                if (collection == "crafting_output_items" || (v.furnace >= 0 && FurnaceSlot(collection) >= 0))
                    return 1;
                return 0;
            }

            bool CollectionValue(const std::string& collection, int index, const std::string& binding,
                                 json::Value& out) const override {
                const HudItem* item = SlotItem(v, collection, index);
                if (!item)
                    return false;
                const auto set = [&](json::Value value) {
                    out = std::move(value);
                    return true;
                };
                const bool empty = item->Empty();
                if (binding == "#hover_text") {
                    if (empty)
                        return set(json::Value(std::string()));
                    const auto name =
                        item->customName.empty() ? assets.ItemName(item->name, item->aux) : std::string{};
                    return set(json::Value(InventoryHoverText(*item, name)));
                }
                if (binding == "#item_id_aux" || binding == "#item_renderer_data")
                    return set(json::Value(empty ? 0.0 : 1.0));
                if (binding == "#inventory_stack_count")
                    return set(
                        json::Value(!empty && item->count > 1 ? std::to_string(item->count) : std::string()));
                if (binding == "#stack_count_visible")
                    return set(json::Value(!empty && item->count > 1));
                if (binding == "#item_durability_visible")
                    return set(json::Value(!empty && item->maxDamage > 0 && item->aux > 0));
                if (binding == "#item_durability_total_amount")
                    return set(json::Value(static_cast<double>(item->maxDamage)));
                if (binding == "#item_durability_current_amount")
                    return set(json::Value(static_cast<double>(std::max(0, item->maxDamage - item->aux))));
                if (binding == "#item_storage_visible" || binding == "#inactive_item" ||
                    binding == "#slot_selected" || binding == "#is_selected_slot" ||
                    binding == "#is_item_locked" || binding == "#item_lock_cell_image_visible")
                    return set(json::Value(false));
                if (binding == "#item_storage_total_amount" || binding == "#item_storage_current_amount")
                    return set(json::Value(0.0));
                return false;
            }

        private:
            const InventoryView& v;
            UiAssets& assets;
        };

        bool HasAnimatedSlot(const LNode& n, const InventoryView& view) {
            if (!n.visible)
                return false;
            if (n.type == "input_panel" && n.enabled && !SlotName(view, n.collection, n.index).empty())
                return true;
            return std::ranges::any_of(n.kids, [&](const auto& child) {
                return HasAnimatedSlot(*child, view);
            });
        }

        const LNode* FindNode(const LNode& n, const std::string& id) {
            if (n.id == id)
                return &n;
            for (const auto& kid : n.kids)
                if (const LNode* found = FindNode(*kid, id))
                    return found;
            return nullptr;
        }
    }

    std::string ChestScreenName(const std::string& titleKey, int rows) {
        if (titleKey == "container.enderchest")
            return "ender_chest_screen";
        if (titleKey == "container.barrel")
            return "barrel_screen";
        if (titleKey == "container.shulkerBox")
            return "shulker_box_screen";
        return rows > 3 ? "large_chest_screen" : "small_chest_screen";
    }

    ChestUi::ChestUi(UiAssets& assets) : assets(assets) {
        animations.Bind(services, library);
        services.radioSelection = &radioSelection;
        services.factoryTemplate = [this](DeferredFactory& factory) {
            BuildReport report;
            return CompileFactory(library, factory, report);
        };
        BindAssetServices(services);
        RegisterHudRenderers(emitter, hudState, services);
        emitter.Register("inventory_item_renderer", [this](const LNode& n, SceneWriter& w) {
            // The selected item is a global cursor binding, even inside a collection row.
            // AddInventoryCursor already draws it above the menu.
            if (n.src && std::ranges::any_of(n.src->bindings, [](const auto& binding) {
                    const auto* name = binding.Find("binding_name");
                    return name && name->StringOrEmpty() == "#inventory_selected_item";
                }))
                return;
            const HudItem* item = current ? SlotItem(*current, n.collection, n.index) : nullptr;
            if (item && !item->Empty())
                w.Item(n.ax, n.ay, n.w, n.h, n.layer, item->Key(), n.alpha, item->enchanted);
        });
        emitter.SetSlotNamer([this](const LNode& n) {
            return current && n.type == "input_panel" ? SlotName(*current, n.collection, n.index)
                                                      : std::string();
        });
    }

    ChestUi::~ChestUi() {
        if (worker.joinable())
            worker.join();
    }

    void ChestUi::ResetInteraction() {
        animations.Restart();
        radioSelection.clear();
        scroll = 0;
        scrollDrag = {};
        ++interactionRevision;
    }

    std::string_view ChestUi::PointerAction(const std::string& command, bool secondary) {
        const bool animate = !animations.host.observedEvents.empty();
        if (animate)
            animations.Sample();
        const auto action =
            emitter.FirePointerAction(animate ? &animations.host : nullptr, command, secondary);
        if (animate && !action.empty())
            ++interactionRevision;
        return action;
    }

    bool ChestUi::SelectTab(std::string_view command) {
        if (!SelectRadio(command, radioSelection))
            return false;
        scroll = 0;
        scrollDrag = {};
        ++interactionRevision;
        return true;
    }

    bool ChestUi::ScrollPointer(float x, float y, bool pressed, bool down) {
        const float previous = scroll;
        const auto& thumb = emitter.Thumb();
        const bool captured = scrollDrag.Update(thumb.Bar(), thumb.horizontal, emitter.ViewportHeight(), x, y,
                                                pressed, down, scroll);
        if (previous != scroll)
            ++interactionRevision;
        return captured;
    }

    void ChestUi::Scroll(float delta) {
        if (delta == 0)
            return;
        const float range = std::max(
            0.0f, std::max(emitter.Thumb().range, emitter.ContentHeight() - emitter.ViewportHeight()));
        const float next = std::clamp(scroll - delta * emitter.ScrollSpeed(), 0.0f, range);
        if (next != scroll) {
            scroll = next;
            ++interactionRevision;
        }
    }

    unsigned ChestUi::InteractionRevision() const {
        return interactionRevision;
    }

    bool ChestUi::CanBuild(std::string_view screen) const {
        if (!Ready())
            return false;
        const auto dot = screen.find('.');
        const auto ns =
            dot == std::string_view::npos ? std::string("chest") : std::string(screen.substr(0, dot));
        return overriddenNamespaces.contains(ns);
    }

    void ChestUi::Reset() {
        if (worker.joinable())
            worker.join();
        state = 0;
        key.clear();
        problem.clear();
        DropLayouts();
        trees.clear();
        overriddenNamespaces.clear();
        library = UiLibrary{};
        hudState = HudState{};
        current = nullptr;
        dumped.clear();
    }

    void ChestUi::DropLayouts() {
        recentLayouts.clear();
        evalCache.Reset();
        animations = ContainerAnimations{};
        contextualTree.reset();
        contextualKey.clear();
        prewarmed = 0;
    }

    void ChestUi::SelectLayout(const std::string& screen, const std::string& title) {
        constexpr size_t maxRecent = 4;
        const std::string wanted = screen + '\n' + title;
        if (contextualKey == wanted)
            return;
        if (contextualTree) {
            if (recentLayouts.size() == maxRecent)
                recentLayouts.erase(recentLayouts.begin());
            recentLayouts.push_back({std::move(contextualKey), std::move(contextualTree),
                                     std::move(evalCache), std::move(animations.host)});
        }
        contextualTree.reset();
        evalCache = {};
        animations.host = {};
        contextualKey = wanted;
        if (const auto kept = std::ranges::find(recentLayouts, wanted, &Layout::key);
            kept != recentLayouts.end()) {
            contextualTree = std::move(kept->tree);
            evalCache = std::move(kept->cache);
            animations.host = std::move(kept->animations);
            recentLayouts.erase(kept);
        } else {
            BuildReport report;
            const std::string reference = screen.contains('.') ? screen : "chest." + screen;
            contextualTree = BuildTree(library, reference, ChestTitleVariables(title), report, true);
        }
        ResetInteraction();
    }

    void ChestUi::Prewarm(int guiW, int guiH) {
        struct Chest {
            const char *screen, *title;
            int rows;
        };
        static constexpr Chest common[] = {{"small_chest_screen", "container.chest", 3},
                                           {"large_chest_screen", "container.chestDouble", 6}};
        if (prewarmed >= std::size(common) || !CanBuild(common[prewarmed].screen))
            return;
        const Chest& chest = common[prewarmed++];
        InventoryView view;
        view.chestRows = chest.rows;
        view.chestSlotCount = chest.rows * 9;
        view.chestItems.resize(static_cast<size_t>(view.chestSlotCount));
        view.title = i18n::Tr(chest.title);
        Evaluate(view, chest.screen, guiW, guiH);
    }

    void ChestUi::Warm(const std::vector<std::string>& packDirs) {
        const std::string wanted = WarmKey(packDirs);
        if (state.load() == 1)
            return;
        if (state.load() != 0 && wanted == key)
            return;
        if (worker.joinable())
            worker.join();
        key = wanted;
        state = 1;
        dumped.clear();
        DropLayouts();
        std::vector<std::string> roots;
        const std::string data = paths::DataDir();
        if (const std::string packUi = ExtractPackUi(data, "pack_ui_chest"); !packUi.empty())
            roots.push_back(packUi + "/ui");
        for (size_t i = packDirs.size(); i-- > 0;)
            roots.push_back(packDirs[i] + "/ui");
        roots.push_back(data + "/ui");
        roots.push_back(data + "/ui_defaults");
        roots.push_back(assets.VanillaRoot() + "/ui");
        worker = std::thread([this, roots]() {
            library.SetRoots(roots);
            trees.clear();
            problem.clear();
            overriddenNamespaces.clear();
            if (!library.Scan()) {
                problem = "no ui folder";
                state = 3;
                return;
            }
            // The last two roots contain Perlin defaults and vanilla samples.
            // Only an actual pack/user chest override needs the JSON renderer.
            for (const char* ns :
                 {"chest", "crafting", "horse", "furnace", "blast_furnace", "smoker", "virtual_container"})
                if (library.DefinedBefore(ns, roots.size() - 2))
                    overriddenNamespaces.insert(ns);
            if (!overriddenNamespaces.contains("chest")) {
                state = 2;
                return;
            }
            Vars vars = ChestTitleVariables(std::string());
            for (const char* screen : kScreens) {
                BuildReport report;
                if (auto tree = BuildTree(library, std::string("chest.") + screen, vars, report, true))
                    trees[screen] = std::move(tree);
            }

            if (!trees.contains("small_chest_screen") || !trees.contains("large_chest_screen")) {
                problem = "chest.small_chest_screen / chest.large_chest_screen could not be built";
                state = 2;
                return;
            }
            state = 2;
        });
    }

    const LNode* ChestUi::Evaluate(const InventoryView& view, const std::string& screen, int guiW, int guiH) {
        SelectLayout(screen, view.title);
        const Node* tree = contextualTree.get();
        if (!tree && !screen.contains('.')) {
            const auto fallback =
                trees.find(view.chestRows > 3 ? "large_chest_screen" : "small_chest_screen");
            if (fallback == trees.end())
                return nullptr;
            tree = fallback->second.get();
        }
        if (!tree)
            return nullptr;
        ChestData data(view, assets);
        services.scrollOffset = scroll;
        // Reuse unchanged slot controls. Item artwork, cursor and tooltip still read the live view.
        services.contentGeneration = (i18n::Lang::Get().Version() << 32) ^ assets.Generation() ^
                                     ((uint64_t(McFont::Instance().Version()) + TenFont::Revision()) << 8);
        animations.Sample();
        return EvaluateTree(*tree, data, services, evalCache, static_cast<float>(guiW),
                            static_cast<float>(guiH));
    }

    bool ChestUi::Build(const InventoryView& view, const std::string& screen, int guiW, int guiH,
                        SceneDoc& doc, float (&panel)[4]) {
        const LNode* root = CanBuild(screen) ? Evaluate(view, screen, guiW, guiH) : nullptr;
        if (!root)
            return false;
        current = &view;
        emitter.SetPointer(view.mouseX, view.mouseY);
        doc = emitter.Emit(*root, static_cast<float>(guiW), static_cast<float>(guiH), EmitLayout::Chest);
        current = nullptr;
        // A fade-in can hide every slot on its first frame. Validate once controls settle.
        if (!SceneHasId(doc, "k", true) && !SceneHasId(doc, "one:k", true) &&
            !SceneHasId(doc, "radio:", true) && !SceneHasId(doc, "s0") &&
            !(animations.Active() && HasAnimatedSlot(*root, view))) {
            animations.host.animating = false;
            problem = "the UI files produced no controls";
            return false;
        }
        SceneBuilder cursor(doc.scene.lists["cursor"]);
        AddInventoryCursor(cursor, view);
        SceneBuilder tooltip(doc.scene.lists["tooltip"]);
        if (emitter.SlotShowsHoverText(view.hoveredId))
            AddInventoryTooltip(tooltip, view, guiW, guiH);
        ui::kit::TopLayer(doc.scene.nodes, static_cast<float>(guiW), static_cast<float>(guiH), "1000",
                          doc.scene.lists["cursor"], doc.scene.lists["tooltip"]);

        const float fallbackH = static_cast<float>(InventoryPanelH(view));
        panel[0] = static_cast<float>(guiW - kInvPanelW) * 0.5f;
        panel[1] = (static_cast<float>(guiH) - fallbackH) * 0.5f;
        panel[2] = static_cast<float>(kInvPanelW);
        panel[3] = fallbackH;
        const LNode* p = FindNode(*root, "root_panel");
        if (!p)
            p = FindNode(*root, "root_screen_panel");
        if (p && p->w > 0 && p->h > 0) {
            panel[0] = p->ax;
            panel[1] = p->ay;
            panel[2] = p->w;
            panel[3] = p->h;
        }

        if (dumped.insert(screen).second) {
            const std::filesystem::path out =
                std::filesystem::path(paths::DataDir()) / "ui_generated" / (screen + ".txt");
            std::error_code ec;
            std::filesystem::create_directories(out.parent_path(), ec);
            std::ofstream f(out, std::ios::binary | std::ios::trunc);
            f << DumpScene(doc);
            for (const std::string& u : emitter.UnknownRenderers())
                Log("chest", "custom renderer not implemented: {}", u);
        }
        return true;
    }
}
