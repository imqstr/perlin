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
                if (name == "#crafting_label_text") {
                    out = json::Value(i18n::Tr("container.crafting"));
                    return true;
                }
                if (name == "#needs_crafting_table") {
                    out = json::Value(false);
                    return true;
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
                // Background 0 is the plain slot and modifier 0 no icon. The other values mark recipe
                // book entries.
                if (binding == "#item_storage_total_amount" || binding == "#item_storage_current_amount" ||
                    binding == "#container_item_background" || binding == "#container_item_modifier")
                    return set(json::Value(0.0));
                if (binding == "#empty_armor_image_visible" || binding == "#empty_offhand_image_visible")
                    return set(json::Value(empty));
                return false;
            }

        private:
            const InventoryView& v;
            UiAssets& assets;
        };

        bool ClosesScreen(const LNode& n) {
            const auto* mappings = n.Get("button_mappings");
            return mappings && std::ranges::any_of(mappings->ArrayOrEmpty(), [](const json::Value& mapping) {
                       const auto* to = mapping.Find("to_button_id");
                       return to && to->StringOrEmpty() == "button.menu_exit";
                   });
        }

        // Packs draw their slots as slot panels or as plain buttons. Until the items arrive, a pack
        // menu may show nothing but its close button.
        bool HasAnimatedControl(const LNode& n, const InventoryView& view, bool empty) {
            if (!n.visible)
                return false;
            if (n.enabled && (n.type == "input_panel" || n.type == "button") &&
                (!SlotName(view, n.collection, n.index).empty() || (empty && ClosesScreen(n))))
                return true;
            return std::ranges::any_of(n.kids, [&](const auto& child) {
                return HasAnimatedControl(*child, view, empty);
            });
        }

        template <class Match> const LNode* FindNodeIf(const LNode& n, const Match& match) {
            if (match(n))
                return &n;
            for (const auto& kid : n.kids)
                if (const LNode* found = FindNodeIf(*kid, match))
                    return found;
            return nullptr;
        }

        const LNode* FindNode(const LNode& n, const std::string& id) {
            return FindNodeIf(n, [&](const LNode& node) {
                return node.id == id;
            });
        }

        template <class Fn> void VisitScrollViews(const LNode& n, const Fn& fn) {
            if (!n.visible)
                return;
            if (n.type == "scroll_view" && n.scrollRange > 0)
                fn(n);
            for (const auto& kid : n.kids)
                VisitScrollViews(*kid, fn);
        }

        constexpr std::string_view kWidgetPrefix = "widget:";

        bool WidgetState(const LNode& toggle) {
            const auto* state = toggle.bag.Find("#toggle_state");
            return state && state->IsBool() ? state->BoolOr() : toggle.Bool("toggle_default_state", false);
        }

        // Whether the game, and not the pack's screen, decides the state of this toggle.
        bool HostToggle(const LNode& toggle, const UiData& data) {
            return toggle.src && std::ranges::any_of(toggle.src->bindings, [&](const json::Value& binding) {
                       const auto* name = binding.Find("binding_name");
                       const auto* target = binding.Find("binding_name_override");
                       if (!name || (target ? target : name)->StringOrEmpty() != "#toggle_state")
                           return false;
                       json::Value value;
                       return data.Global(std::string(name->StringOrEmpty()), value);
                   });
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
        services.scrollOffsets = &scrollOffsets;
        services.factoryTemplate = [this](DeferredFactory& factory) {
            BuildReport report;
            return CompileFactory(library, factory, report);
        };
        BindAssetServices(services);
        RegisterHudRenderers(emitter, hudState, services);
        RegisterPlayerPreviews(emitter);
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
        emitter.SetWidgetNamer([this](const LNode& n) {
            const bool toggle = n.type == "toggle" && !n.Bool("radio_toggle_group", false) && current &&
                                !HostToggle(n, ChestData(*current, this->assets));
            return n.enabled && (toggle || n.type == "edit_box") ? std::string(kWidgetPrefix) + n.instanceKey
                                                                 : std::string();
        });
        emitter.SetEditText([this](const LNode& n, std::string& text, std::string&, bool& focused) {
            if (const auto it = typed.find(n.instanceKey); it != typed.end())
                text = it->second;
            focused = n.instanceKey == editBox;
            return true;
        });
    }

    ChestUi::~ChestUi() {
        if (worker.joinable())
            worker.join();
    }

    void ChestUi::ResetInteraction() {
        animations.Restart();
        radioSelection.clear();
        scrollOffsets.clear();
        scrollDrag = {};
        typed.clear();
        editBox.clear();
        if (!widgets.empty()) {
            widgets.clear();
            services.controlOverrides = nullptr;
            evalCache.Reset();
            layout = nullptr;
        }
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

    bool ChestUi::PressWidget(std::string_view command) {
        if (Editing()) {
            editBox.clear();
            ++interactionRevision;
        }
        if (SelectRadio(command, radioSelection)) {
            scrollOffsets.clear();
            scrollDrag = {};
            ++interactionRevision;
            return true;
        }
        if (!layout || !command.starts_with(kWidgetPrefix))
            return false;
        command.remove_prefix(kWidgetPrefix.size());
        const LNode* widget = FindNodeIf(*layout, [&](const LNode& n) {
            return n.instanceKey == command;
        });
        if (!widget)
            return false;
        if (widget->type != "edit_box") {
            SetWidget(widget->instanceKey, "#toggle_state", json::Value(!WidgetState(*widget)));
            return true;
        }
        const std::string text = widget->Str("text_control", "display_text");
        const LNode* label = FindNodeIf(*widget, [&](const LNode& n) {
            return n.type == "label" && n.id == text;
        });
        if (!label)
            return false;
        const auto* property = label->bag.Find("#property_field");
        editBox = widget->instanceKey;
        editLabel = label->instanceKey;
        editProperty = property ? property->StringOr("#item_name") : "#item_name";
        editLimit = static_cast<size_t>(std::clamp(widget->Num("max_length", 256), 0.0, 4096.0));
        ++interactionRevision;
        return true;
    }

    void ChestUi::SetWidget(std::string path, const std::string& property, json::Value value) {
        if (!services.controlOverrides) {
            // The engine evaluates faster without this hook, and what it evaluated before does not
            // know that the hook can change it.
            services.controlOverrides = [this](std::string_view control) -> const Vars* {
                const auto it = widgets.find(control);
                return it == widgets.end() ? nullptr : &it->second;
            };
            evalCache.Reset();
            layout = nullptr;
        }
        widgets[std::move(path)].insert_or_assign(property, std::move(value));
        ++interactionRevision;
    }

    void ChestUi::ScrollTo(const LNode& view, float offset) {
        if (offset == view.scrollOffset)
            return;
        scrollOffsets.insert_or_assign(view.instanceKey, offset);
        ++interactionRevision;
    }

    bool ChestUi::ScrollPointer(float x, float y, bool pressed, bool down) {
        if (!layout)
            return false;
        const LNode* view = nullptr;
        SceneEmitter::ScrollThumb thumb;
        VisitScrollViews(*layout, [&](const LNode& candidate) {
            const LNode* box = FindNodeIf(candidate, SceneEmitter::IsScrollBar);
            if (!box)
                return;
            const auto bar = SceneEmitter::ThumbOf(*box);
            if (scrollDrag.active ? candidate.instanceKey == draggedView
                                  : bar.Bar().Contains(bar.horizontal ? y : x, bar.horizontal ? x : y)) {
                view = &candidate;
                thumb = bar;
            }
        });
        if (!view) {
            scrollDrag = {};
            return false;
        }
        float offset = view->scrollOffset;
        const bool captured = scrollDrag.Update(thumb.Bar(), thumb.horizontal, view->scrollViewportLength, x,
                                                y, pressed, down, offset);
        if (captured)
            draggedView = view->instanceKey;
        ScrollTo(*view, offset);
        return captured;
    }

    void ChestUi::Scroll(float delta, float x, float y) {
        if (delta == 0 || !layout)
            return;
        const LNode* pointed = nullptr;
        const LNode* longest = nullptr;
        VisitScrollViews(*layout, [&](const LNode& view) {
            if (x >= view.ax && x < view.ax + view.w && y >= view.ay && y < view.ay + view.h)
                pointed = &view;
            if (!longest || view.scrollRange > longest->scrollRange)
                longest = &view;
        });
        const LNode* view = pointed ? pointed : longest;
        if (!view)
            return;
        const float speed = std::clamp(static_cast<float>(view->Num("scroll_speed", 16.0)), 0.f, 65536.f);
        ScrollTo(*view, std::clamp(view->scrollOffset - delta * speed, 0.f, view->scrollRange));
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
        layout = nullptr;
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
        layout = nullptr;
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
        // Reuse unchanged slot controls. Item artwork, cursor and tooltip still read the live view.
        services.contentGeneration = (i18n::Lang::Get().Version() << 32) ^ assets.Generation() ^
                                     ((uint64_t(McFont::Instance().Version()) + TenFont::Revision()) << 8);
        animations.Sample();
        layout = EvaluateTree(*tree, data, services, evalCache, static_cast<float>(guiW),
                              static_cast<float>(guiH));
        return layout;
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
        const bool empty = std::ranges::all_of(view.chestItems, &HudItem::Empty);
        // A fade-in can hide every slot on its first frame. Validate once controls settle.
        if (!SceneHasId(doc, "k", true) && !SceneHasId(doc, "one:k", true) &&
            !SceneHasId(doc, "radio:", true) && !SceneHasId(doc, "s0") &&
            !(empty && SceneHasId(doc, "close")) &&
            !(animations.Active() && HasAnimatedControl(*root, view, empty))) {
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
