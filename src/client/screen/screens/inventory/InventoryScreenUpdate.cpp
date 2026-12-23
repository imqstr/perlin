#include "client/screen/screens/inventory/CreativeScroll.hpp"
#include "client/screen/screens/inventory/InventoryBindings.hpp"
#include "client/screen/screens/books/BookLayout.hpp"
#include "client/systems/text/McFont.hpp"
#include "client/ui/GuiViewport.hpp"
#include "client/screen/screens/inventory/InventoryScreen.hpp"
#include "client/screen/screens/inventory/CreativeScreen.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/ui/Hud.hpp"
#include "client/systems/preview/PreviewWorld.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "util/Strings.hpp"
#include "client/ui/ChatLog.hpp"
#include "client/ui/ItemTooltip.hpp"
#include "client/ui/TextEdit.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "protocol/Types.hpp"
#include "util/Env.hpp"
#include "util/Platform.hpp"
#include "util/Log.hpp"
#include <optional>

namespace perlin::screen {
    namespace {
        constexpr auto kChestWarmInterval = std::chrono::seconds(1);
        constexpr auto kMountOpenTimeout = std::chrono::milliseconds(450);
        constexpr auto kRecipeRefreshInterval = std::chrono::milliseconds(300);
        constexpr auto kRecipePreviewInterval = std::chrono::milliseconds(1500);

        ui::HudItem* DragTarget(ui::InventoryView& view, int address) {
            if (address < inventory::kArmor0)
                return &view.slots[static_cast<size_t>(address)];
            if (address < inventory::kOffhand)
                return &view.armor[static_cast<size_t>(address - inventory::kArmor0)];
            if (address == inventory::kOffhand)
                return &view.offhand;
            if (address < inventory::kOutput)
                return &view.craft[static_cast<size_t>(address - inventory::kCraft0)];
            if (address >= inventory::kWork0 && address < inventory::kPlayerSlots)
                return &view.work[static_cast<size_t>(address - inventory::kWork0)];
            if (address >= inventory::kChest0 && address < inventory::kChest0 + inventory::kChestCount)
                return &view.chestItems[static_cast<size_t>(address - inventory::kChest0)];
            return nullptr;
        }

        // Preview only. The session distributes the actual stack on release.
        void PreviewDrag(ui::InventoryView& view, int button, const std::vector<int>& slots) {
            if (button == 0 || slots.size() < 2 || view.cursor.Empty())
                return;

            std::vector<ui::HudItem*> targets;
            for (int address : slots) {
                auto* item = DragTarget(view, address);
                if (item &&
                    (item->Empty() || (item->name == view.cursor.name && item->aux == view.cursor.aux)))
                    targets.push_back(item);
            }
            if (targets.size() < 2)
                return;

            int remaining = view.cursor.count;
            const int perSlot = button == 2 ? 1 : std::max(1, remaining / static_cast<int>(targets.size()));
            for (auto* item : targets) {
                const int amount = std::min(perSlot, remaining);
                if (amount <= 0)
                    break;
                if (item->Empty()) {
                    const ui::HudItem stack = view.cursor;
                    *item = stack;
                    item->count = amount;
                } else {
                    item->count += amount;
                }
                remaining -= amount;
            }
            view.cursor.count = remaining;
            if (remaining <= 0)
                view.cursor = ui::HudItem{};
        }
    }

    void InventoryScreen::ApplyServerOptions(GameSession& live) {
        const auto options = live.ServerUi().InventoryOptions();
        if (optionsSession != &live || options.serial == 0) {
            optionsSession = &live;
            optionsSerialSeen = 0;
            recipeFilter = false;
        }
        if (options.serial == 0 || (options.serial == optionsSerialSeen && workbench == optionsWorkbench))
            return;
        optionsSerialSeen = options.serial;
        optionsWorkbench = workbench;
        recipeFilter = options.filtering;
        using LeftTab = proto::SetPlayerInventoryOptionsPacketLeftTab;
        constexpr int firstTab = static_cast<int>(LeftTab::Construction);
        if (options.leftTab >= firstTab && options.leftTab <= static_cast<int>(LeftTab::Survival)) {
            creative.tab = options.leftTab - firstTab;
            creative.scroll = 0.0f;
            creative.signature.clear();
        }
        using Layout = proto::SetPlayerInventoryOptionsPacketLayout;
        const auto layout = static_cast<Layout>(workbench ? options.craftingLayout : options.layout);
        if (layout >= Layout::InventoryOnly && layout <= Layout::RecipeBookOnly) {
            book = layout != Layout::InventoryOnly;
            bookInit = true;
        }
        bookPage = 0;
        recipeAt = {};
        signature.clear();
    }

    Claim InventoryScreen::Update(Frame& frame) {
        UpdateInventory(frame.hud, frame.live, frame.fbW, frame.fbH);
        return Claim::None;
    }

    void InventoryScreen::UpdateInventory(ui::Hud& hud, GameSession* live, int fbW, int fbH) {
        const bool javaSessionActive = live && live->gameEdition() == SessionEdition::Java;
        const bool bedrockSessionActive = live && !javaSessionActive;
        const bool preview = PERLIN_ENV("PERLIN_PREVIEW_INVENTORY") != nullptr;
        const auto now = Clock::now();
        if (live)
            live->PumpInventory();
        const bool canOpen = (live || preview) && !host.screens.IsOpen(Id::Death) &&
                             !host.screens.IsOpen(Id::Form) && !host.screens.IsOpen(Id::Pause) &&
                             !host.chat.IsOpen() && host.hudState.mode != ui::GameMode::Spectator;
        const bool workbenchOpened = live && live->TakeWorkbenchOpened();
        const bool horseOpened = live && live->TakeHorseOpened();
        const bool chestOpened = live && live->TakeChestOpened();
        if (chestOpened)
            menuPage = 0;

        if (bedrockSessionActive) {
            if (now - lastWarm > kChestWarmInterval) {
                lastWarm = now;
                this->chestUi.Warm(host.serverPackDirectories());
            }
        }
        if (((!this->IsOpen() && (workbenchOpened || horseOpened || chestOpened)) ||
             (chestOpened && bedrockSessionActive)) &&
            !host.screens.IsOpen(Id::Death)) {
            if (chestOpened && bedrockSessionActive)
                this->chestUi.Warm(host.serverPackDirectories());
            Open(now);
        }
        if (!this->IsOpen() && canOpen &&
            (host.inputManager.Pressed(Action::Inventory) || (preview && !this->previewOpened))) {
            this->previewOpened = true;
            Open(now);
            if (live) {

                if (live->Movement().RidingUid() != 0 && live->Inventory().OpenMount()) {
                    this->mountAsk = now;
                } else {
                    live->Inventory().Open();
                    this->mountAsk = {};
                }
            }
        }
        if (this->IsOpen() && live && this->mountAsk != TimePoint{} &&
            now - this->mountAsk > kMountOpenTimeout) {
            this->mountAsk = {};
            if (live->Movement().RidingUid() != 0 && !live->HorseOpen())
                live->Inventory().Open();
        }
        const auto [scale, guiW, guiH] = ui::OverlayViewport(hud, fbW, fbH);
        if (!this->IsOpen()) {
            if (bedrockSessionActive && scale > 0)
                this->chestUi.Prewarm(guiW, guiH);
            return;
        }
        bool close = false;
        const auto guiButtons = host.inputManager.TakeGuiButtons();
        if constexpr (platform::kMobile) {
            // Handle taps before any slot, outside-drop or creative inventory action.
            // Both edges of a short tap can arrive in the same frame.
            const ui::InventoryCloseButton bounds(guiW);
            for (const auto& event : guiButtons) {
                if (event.type == InputEvent::MouseDown && event.key == Mouse::Left &&
                    bounds.Contains(event.x / static_cast<float>(scale),
                                    event.y / static_cast<float>(scale))) {
                    close = true;
                    break;
                }
            }
        }
        this->workbench =
            live ? live->WorkbenchOpen() : (preview && PERLIN_ENV("PERLIN_PREVIEW_WORKBENCH") != nullptr);
        this->horse = live && live->HorseOpen();
        const char* previewChest = preview ? PERLIN_ENV("PERLIN_PREVIEW_CHEST") : nullptr;
        this->chest = (live && live->ChestOpen()) || previewChest;
        if (live)
            ApplyServerOptions(*live);
        if (preview && !this->bookInit && PERLIN_ENV("PERLIN_PREVIEW_BOOK")) {
            this->bookInit = true;
            this->book = true;
        }
        const bool creativeMode = (live || preview) && host.hudState.mode == ui::GameMode::Creative &&
                                  !this->workbench && !this->horse && !this->chest;
        const bool searching = creativeMode && (javaSessionActive ? javaTab == java::creative::kSearchTab
                                                                  : creative.tab == ui::kCreativeSearchTab);
        if (host.screens.IsOpen(Id::Death) || (live && live->Inventory().TakeServerClose()))
            close = true;
        if (this->closeClicked) {
            this->closeClicked = false;
            close = true;
        }
        std::optional<session::JavaScreenView> javaScreen;
        if (javaSessionActive)
            javaScreen = live->javaScreens.Snapshot();
        const bool anvilTyping = javaScreen && javaScreen->kind == ui::kJavaAnvil && javaScreen->anvilFocused;
        const bool packTyping = this->jsonPanel && this->chestUi.Editing();
        wantsKeyboard = searching || anvilTyping || packTyping;
        for (const auto& t : host.inputManager.TakeTyped()) {
            if (close || now - this->openedAt < kOpeningDelay)
                continue;
            if (!t.character && t.key == Key::Escape)
                close = true;
            else if (packTyping) {
                ui::TextEdit::Focused().Apply(t, this->chestUi.EditedText(),
                                              ui::TextLimits{.maxChars = this->chestUi.EditLimit()});
                this->chestUi.ApplyEdit();
            } else if (creativeMode && javaSessionActive && JavaCreativeKey(*live, t))
                continue;
            else if (anvilTyping) {
                // GuiRepair.keyTyped: every key the focused GuiTextField handles renames.
                std::string text = javaScreen->anvilText;
                ui::TextLimits limits{.maxBytes = 120, .maxChars = 30, .accept = [](uint32_t c) {
                                          return java::AllowedChar(c);
                                      }};
                if (ui::TextEdit::Focused().Apply(t, text, limits))
                    live->javaScreens.EditAnvilName(text);
                else if (MatchesBinding(t, Action::Inventory))
                    close = true;
            } else if (searching &&
                       ui::TextEdit::Focused().Apply(t, creative.search, ui::TextLimits{.maxBytes = 50}))
                continue;
            else if (MatchesBinding(t, Action::Inventory) && !searching)
                close = true;
            else if (MatchesBinding(t, Action::Drop) && live && this->hoverAddr >= 0)
                live->Inventory().DropSlot(this->hoverAddr, t.ctrl);
            else if (MatchesBinding(t, Action::SwapOffhand) && live && this->hoverAddr >= 0)
                live->Inventory().SwapOffhand(this->hoverAddr);
            else if (live && this->hoverAddr >= 0) {
                for (int h = 0; h < 9; h++)
                    if (MatchesBinding(t, static_cast<Action>(static_cast<int>(Action::Hotbar1) + h))) {
                        live->Inventory().HotbarKey(this->hoverAddr, h);
                        break;
                    }
            }
        }
        if (close) {
            if (live)
                live->Inventory().Close();
            hud.Overlay().ClearOverlay();
            host.screens.Close(*this);
            this->hoverId.clear();
            this->hover = -1;
            this->hoverAddr = -1;
            if (!host.chat.IsOpen() && !host.screens.IsOpen(Id::Death))
                host.input.SetTextMode(false);
            return;
        }

        if (creativeMode && javaSessionActive) {
            UpdateJavaCreative(hud, *live, fbW, fbH);
            return;
        }
        if (creativeMode || (preview && PERLIN_ENV("PERLIN_PREVIEW_CREATIVE") && !this->workbench)) {
            UpdateCreative(hud, live, fbW, fbH);
            return;
        }

        if (PERLIN_ENV("PERLIN_PREVIEW_ADV"))
            host.advancedTooltips = true;
        ui::InventoryView v;
        int chestSlotCount = 0;
        v.javaEdition = javaSessionActive;
        v.java1122 = live && live->IsJava1122();
        v.java1201 = v.javaEdition && live->ServerProtocol() == static_cast<int>(java::Version::Release1201);
        v.advancedTooltips = host.advancedTooltips;
        if (live) {
            const auto inv = live->GetInventory();
            chestSlotCount = inv.chestSlots;
            v.chestSlotCount = chestSlotCount;
            v.virtualContainer = inv.virtualContainer;
            for (int i = 0; i < 9; i++)
                v.slots[i] = ToHudItem(inv.hotbar[i]);
            for (int i = 0; i < 27; i++)
                v.slots[9 + i] = ToHudItem(inv.main[i]);
            for (int i = 0; i < 4; i++) {
                v.armor[i] = ToHudItem(inv.armor[i]);
                v.craft[i] = ToHudItem(inv.craft[i]);
            }
            for (int i = 0; i < 9; i++)
                v.work[i] = ToHudItem(inv.work[i]);
            v.horse = inv.horseOpen;
            v.horseChest = inv.horseChestSlots;
            for (int i = 0; i < inventory::kHorseCount; i++)
                v.horseItems[static_cast<size_t>(i)] = ToHudItem(inv.horse[i]);
            if (inv.furnaceKind >= 0) {
                v.furnace = inv.furnaceKind;
                v.chestRows = -1;
                for (int i = 0; i < 3; i++)
                    v.chestItems[static_cast<size_t>(i)] = ToHudItem(inv.chest[i]);
                const auto progress = live->Inventory().Furnace();
                v.cook = progress.cook;
                v.burn = progress.burn;
                v.title = i18n::Tr(inv.furnaceKind == 1   ? "container.blast_furnace"
                                   : inv.furnaceKind == 2 ? "container.smoker"
                                                          : "container.furnace");
            } else if (inv.chestOpen) {
                v.chestRows = inv.chestFitRows      ? std::clamp((inv.chestSlots + 8) / 9, 1, 6)
                              : inv.chestSlots > 27 ? 6
                                                    : 3;
                v.chestItems.resize(inv.chest.size());
                std::ranges::transform(inv.chest, v.chestItems.begin(), ToHudItem);
                if (!inv.chestCustomName.empty())
                    v.title = inv.chestCustomName;
                else
                    v.title = i18n::Tr(v.chestRows == 6 && inv.chestTitle == "container.chest"
                                           ? "container.chestDouble"
                                           : inv.chestTitle);
                // Bedrock opens entity-owned containers (NPC shops, minecarts, boats) in
                // small_chest_screen whatever their size; only a paired chest block gets the large
                // screen. Server packs rely on it: Hive's shops are small_chest_screen variants chosen
                // by a title marker ("@@@4Item Shop" selects a four-row grid). The row count is only
                // a guess for Java and for Perlin's own chest layout.
                const bool bedrockActorContainer = inv.chestFitRows && bedrockSessionActive;
                this->chestScreen = ui::ChestScreenName(
                    inv.chestFitRows ? "container.chest" : inv.chestTitle,
                    v.virtualContainer || chestSlotCount > inventory::kChestCount || bedrockActorContainer
                        ? 3
                        : v.chestRows);
            }
            v.offhand = ToHudItem(inv.offhand);
            v.output = ToHudItem(inv.output);
            v.cursor = ToHudItem(inv.cursor);
            v.selectedHotbar = inv.selected;
        } else {
            for (int i = 0; i < 9; i++)
                v.slots[i] = host.hudState.hotbar[i];
            v.slots[9].name = "minecraft:cobblestone";
            v.slots[9].count = 64;
            v.slots[10].name = "minecraft:oak_planks";
            v.slots[10].count = 12;
            v.slots[20].name = "minecraft:diamond";
            v.slots[20].count = 3;
            for (int i = 0; i < 4; i++)
                v.armor[i] = host.hudState.armorItems[i];
            v.selectedHotbar = host.hudState.selectedSlot;
            if (previewChest) {
                v.chestRows = std::atoi(previewChest) > 27 ? 6 : 3;
                static const char* const kLoot[] = {"minecraft:iron_ingot", "minecraft:bread",
                                                    "minecraft:diamond_sword", "minecraft:oak_log",
                                                    "minecraft:gold_ingot"};
                for (int i = 0; i < v.chestRows * 9; i += 4) {
                    v.chestItems[static_cast<size_t>(i)].name = kLoot[(i / 4) % 5];
                    v.chestItems[static_cast<size_t>(i)].count = i % 3 == 0 ? 1 : 16 + i;
                }
                v.title = i18n::Tr(v.chestRows == 6 ? "container.chestDouble" : "container.chest");
                this->chestScreen = ui::ChestScreenName("container.chest", v.chestRows);
            }
        }

        if (javaScreen) {
            const int k = javaScreen->kind;
            if (k == ui::kJavaHopper || k == ui::kJavaDispenser || k == ui::kJavaBrewing ||
                k == ui::kJavaEnchanting || k == ui::kJavaAnvil || k == ui::kJavaBeacon ||
                k == ui::kJavaVillager || k == ui::kJavaHorse ||
                java::WorkstationFor(static_cast<java::WindowKind>(k))) {
                v.javaKind = k;
                v.java = std::move(*javaScreen);

                const auto& controls = v.java.controls;
                const int last = std::max(0, static_cast<int>(controls.choices.size()) - 1);
                menuPage = std::clamp(menuPage, 0, last / ui::kMenuRows);
                v.menuPage = menuPage;

                if (!controls.page.empty()) {
                    book::Page page;
                    page.text = controls.page;
                    const auto measure = [this](const std::string& text, bool bold) {
                        return host.bookFont ? host.bookFont->Width(text, 1.f, bold) : 6.f;
                    };

                    const auto layout = ui::booklayout::Wrap(page, 148, measure);
                    for (const auto& line : layout.lines)
                        v.lecternLines.push_back(page.text.substr(line.begin, line.end - line.begin));
                }
            }
        }
        v.effects = host.hudState.effects;
        PreviewDrag(v, dragButton, dragSlots);
        v.workbench = this->workbench;
        const bool bookAllowed = ui::SupportsCraftingBook(v);
        v.bookOpen = bookAllowed && this->book;
        if (v.java1201 && bookAllowed) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - openedAt);
            const auto previewItems = live->javaScreens.RecipePreview(
                static_cast<size_t>(elapsed.count() / kRecipePreviewInterval.count()));
            for (size_t i = 0; i < previewItems.size(); ++i)
                v.recipePreview[i] = ToHudItem(previewItems[i]);
        }

        if (v.bookOpen && now - this->recipeAt > kRecipeRefreshInterval) {
            this->recipeAt = now;
            std::vector<GameSession::RecipeEntry> all;
            if (live) {
                all = live->GetRecipes(this->workbench ? 3 : 2);
            } else {
                static const char* const kNames[] = {"minecraft:oak_planks",     "minecraft:stick",
                                                     "minecraft:crafting_table", "minecraft:torch",
                                                     "minecraft:wooden_pickaxe", "minecraft:chest",
                                                     "minecraft:furnace",        "minecraft:bread"};
                for (int i = 0; i < 26; i++) {
                    GameSession::RecipeEntry e;
                    e.index = i;
                    e.craftable = i % 3 != 0;
                    e.out.name = kNames[i % 8];
                    e.out.count = i % 5 == 0 ? 4 : 1;
                    all.push_back(e);
                }
            }
            std::ranges::stable_sort(all, [](const auto& a, const auto& b) {
                return a.craftable && !b.craftable;
            });
            if (recipeFilter)
                std::erase_if(all, [](const auto& recipe) {
                    return !recipe.craftable;
                });
            this->recipeAll = std::move(all);
        }
        if (v.bookOpen) {
            constexpr int perPage = ui::kBookCols * ui::kBookRows;
            v.bookPages = std::max(1, static_cast<int>((this->recipeAll.size() + perPage - 1) / perPage));
            this->bookPage = std::clamp(this->bookPage, 0, v.bookPages - 1);
            v.bookPage = this->bookPage;
            v.recipes.clear();
            for (int n = 0; n < perPage; n++) {
                const size_t at = static_cast<size_t>(this->bookPage * perPage + n);
                if (at >= this->recipeAll.size())
                    break;
                ui::RecipeCard c;
                c.out = ToHudItem(this->recipeAll[at].out);
                c.craftable = this->recipeAll[at].craftable;
                c.index = this->recipeAll[at].index;
                v.recipes.push_back(std::move(c));
            }
        }

        std::string jsonScreen = this->chestScreen;
        if (v.virtualContainer && this->chestUi.CanBuild("virtual_container.virtual_container_screen"))
            jsonScreen = "virtual_container.virtual_container_screen";
        else if (v.furnace >= 0)
            jsonScreen = v.furnace == 1   ? "blast_furnace.blast_furnace_screen"
                         : v.furnace == 2 ? "smoker.smoker_screen"
                                          : "furnace.furnace_screen";
        else if (v.horse)
            jsonScreen = "horse.horse_screen";
        else if (v.chestRows <= 0)
            jsonScreen = v.workbench ? "crafting.crafting_screen" : "crafting.inventory_screen";
        const bool useCustomLayout = !v.javaEdition && this->chestUi.CanBuild(jsonScreen);
        const glm::vec2 pointer = screen::PointerOrPreview(host.input);
        float mx = pointer.x, my = pointer.y;
        const float gx = mx / static_cast<float>(scale), gy = my / static_cast<float>(scale);
        if (this->jsonPanel)
            this->chestUi.Scroll(host.inputManager.Scroll(), gx, gy);
        const bool pointerDown = host.input.IsMouseDown(Mouse::Left);
        const bool scrollCaptured =
            this->jsonPanel &&
            this->chestUi.ScrollPointer(gx, gy, pointerDown && !this->leftDown && this->dragButton == 0,
                                        pointerDown);
        this->mouseX = gx;
        this->mouseY = gy;
        if (hud.Overlay().HasOverlay()) {
            hud.Overlay().MouseMove(gx, gy);
            hud.UpdateOverlay(fbW, fbH, host.options.guiScale);
            this->hoverId = hud.Overlay().OverlayHover();
            this->hoverAddr = ui::InventoryAddrFromId(this->hoverId);
        }
        v.hovered = this->hoverAddr;
        v.hoveredId = this->hoverId;
        v.mouseX = gx;
        v.mouseY = gy;

        std::string signature = std::to_string(guiW) + "x" + std::to_string(guiH) + "|" +
                                std::to_string(this->hoverAddr) + this->hoverId + (v.bookOpen ? "B" : "b") +
                                std::to_string(this->bookPage) + (this->workbench ? "W" : "w") +
                                (v.javaEdition ? "J" : "j") + (v.java1122 ? "340" : "") +
                                std::to_string(v.recipes.size());
        if (useCustomLayout)
            signature += jsonScreen + ":" + std::to_string(this->chestUi.InteractionRevision());
        for (const auto& e : v.effects)
            signature += std::to_string(e.id) + ":" + std::to_string(e.amplifier) + ":" +
                         std::to_string(e.ticks / 20) + ";";
        if (v.javaKind >= 0) {
            signature +=
                "JK" + std::to_string(v.javaKind) + "L" + std::to_string(v.java.xpLevel) + v.java.anvilText +
                (v.java.anvilFocused ? "F" : "f") + (v.java.anvilEnabled ? "E" : "e") +
                (v.java.beaconConfirm ? "C" : "c") + "T" + std::to_string(v.java.tradeIndex) + "/" +
                std::to_string(v.java.trades.size()) +
                (v.java.tradeIndex >= 0 && v.java.tradeIndex < static_cast<int>(v.java.trades.size()) &&
                         v.java.trades[static_cast<size_t>(v.java.tradeIndex)].disabled
                     ? "D"
                     : "d");
            const auto& controls = v.java.controls;
            signature += "M" + std::to_string(v.menuPage) + "/" + std::to_string(controls.pages) +
                         (controls.mayTakeBook ? "Y" : "N") + controls.page;
            for (const auto& choice : controls.choices)
                signature += "|" + choice.id + "=" + choice.label;

            for (int p : v.java.property)
                signature += "," + std::to_string(p);
            for (bool ok : v.java.enchantOk)
                signature += ok ? "1" : "0";
        }
        const auto sig = [&](const ui::HudItem& it) {
            signature += it.Key() + ":" + std::to_string(it.count) + ":" + std::to_string(it.aux) +
                         (it.enchanted ? "g" : "") + std::to_string(it.enchants.size()) +
                         (it.hasColor ? std::to_string(it.color) : "") + "d" +
                         std::to_string(ui::DialFrame(it.name)) + ";";
            if (useCustomLayout)
                ui::AppendInventoryTextSignature(signature, it);
        };
        for (const auto& it : v.slots)
            sig(it);
        for (const auto& it : v.armor)
            sig(it);
        if (v.java1201) {
            signature += "763";
            for (const auto& item : v.recipePreview)
                sig(item);
        }

        for (const auto& it : v.craft)
            sig(it);
        for (const auto& it : v.work)
            sig(it);
        if (v.chestRows > 0) {
            if (!v.javaEdition)
                this->chestUi.Warm(host.serverPackDirectories());
            signature += "K" + std::to_string(v.chestRows) + ":" + std::to_string(v.chestSlotCount) + v.title;
            for (const auto& it : v.chestItems) {
                sig(it);
                if (!useCustomLayout)
                    signature += std::to_string(it.customName.size()) + ":" + it.customName;
            }
        }
        if (v.furnace >= 0)
            signature += "F" + std::to_string(v.furnace) + ":" +
                         std::to_string(static_cast<int>(v.cook * 24)) + ":" +
                         std::to_string(static_cast<int>(v.burn * 13));
        if (v.horse) {
            signature += "H" + std::to_string(v.horseChest);
            for (const auto& it : v.horseItems)
                sig(it);
        }
        for (const auto& c : v.recipes) {
            signature += c.craftable ? "c" : "n";
            sig(c.out);
        }
        sig(v.offhand);
        sig(v.output);
        sig(v.cursor);
        if (signature != this->signature || !hud.Overlay().HasOverlay() ||
            (useCustomLayout && this->chestUi.NeedsAnimationFrame(gx, gy))) {
            this->signature = signature;
            std::string error;
            ui::SceneDoc chestDoc;
            this->jsonPanel =
                useCustomLayout && this->chestUi.Build(v, jsonScreen, guiW, guiH, chestDoc, this->panel);
            if (useCustomLayout && !this->jsonPanel && this->chestUi.Problem() != this->chestProblem) {
                this->chestProblem = this->chestUi.Problem();
                if (!this->chestProblem.empty())
                    Log("chest", "json ui: {}, using the built-in layout", this->chestProblem);
            }
            if (this->jsonPanel &&
                !hud.Overlay().SetOverlay(ui::WithInventoryClose(std::move(chestDoc), guiW), error)) {
                Log("chest", "{}, using the built-in layout", error);
                this->jsonPanel = false;
            }
            if (!this->jsonPanel)
                hud.Overlay().SetOverlay(
                    ui::WithInventoryClose(ui::BuildInventoryScreen(v, guiW, guiH), guiW), error);
            hud.Overlay().MouseMove(gx, gy);
            hud.UpdateOverlay(fbW, fbH, host.options.guiScale);
            this->hoverId = hud.Overlay().OverlayHover();
            this->hoverAddr = ui::InventoryAddrFromId(this->hoverId);
        }
        hud.Overlay().MoveOverlayElement("cursor", static_cast<int>(gx) - 8, static_cast<int>(gy) - 8);
        {
            int tx, ty;
            ui::PlaceTooltip(static_cast<int>(gx), static_cast<int>(gy), guiW, guiH, tx, ty);
            hud.Overlay().MoveOverlayElement("tip", tx, ty);
        }
        hud.UpdateOverlay(fbW, fbH, host.options.guiScale);

        const bool left = host.input.IsMouseDown(Mouse::Left), right = host.input.IsMouseDown(Mouse::Right);
        // Bedrock container input is transition-based, not frame-sampled. The
        // open transition consumes the opening click instead of suppressing
        // every interaction for 150 ms (which also swallowed fast menu clicks).
        if (live && !v.javaEdition && this->chest && v.furnace < 0) {
            auto validSlot = [&](int addr) {
                return (addr >= 0 &&
                        addr < (this->jsonPanel ? ui::kInvAddrOffhand + 1 : ui::kInvAddrArmor)) ||
                       (addr >= ui::kInvAddrChest && addr - ui::kInvAddrChest < chestSlotCount);
            };
            auto hit = [&](float x, float y) {
                hud.Overlay().MouseMove(x, y);
                hud.UpdateOverlay(fbW, fbH, host.options.guiScale);
                return hud.Overlay().OverlayHover();
            };
            auto click = [&](int addr, bool isRight, bool shift) {
                if (!validSlot(addr) || host.dispatchSlotClick(addr, isRight, shift))
                    return;
                if (shift)
                    live->Inventory().ShiftClick(addr);
                else
                    live->Inventory().ClickSlot(addr, isRight);
            };
            auto addDragSlot = [&](int addr) {
                if (validSlot(addr) && std::ranges::find(this->dragSlots, addr) == this->dragSlots.end())
                    this->dragSlots.push_back(addr);
            };
            auto outside = [&](float x, float y) {
                const int px = ui::InventoryPanelX(v, guiW), ph = ui::InventoryPanelH(v),
                          py = (guiH - ph) / 2;
                return this->jsonPanel
                           ? x < this->panel[0] || y < this->panel[1] ||
                                 x > this->panel[0] + this->panel[2] || y > this->panel[1] + this->panel[3]
                           : x < px || y < py || x > px + ui::InventoryPanelW(v) || y > py + ph;
            };
            for (const auto& event : guiButtons) {
                const float x = event.x / static_cast<float>(scale), y = event.y / static_cast<float>(scale);
                if (event.type != InputEvent::MouseMove && event.key == Mouse::Left && this->jsonPanel &&
                    (scrollCaptured || this->chestUi.ScrollPointer(x, y, event.type == InputEvent::MouseDown,
                                                                   event.type == InputEvent::MouseDown)))
                    continue;
                const auto id = hit(x, y);
                const int addr = ui::InventoryAddrFromId(id);
                if (event.type == InputEvent::MouseMove) {
                    if (this->dragButton != 0)
                        addDragSlot(addr);
                    continue;
                }
                const bool isRight = event.key == Mouse::Right;
                const int button = isRight ? 2 : 1;
                if (event.type == InputEvent::MouseDown) {
                    if (this->dragButton != 0)
                        continue;
                    // Only a physical press on an open container cell can drop its stack. Never
                    // let pack mappings turn a player inventory or hotbar click into a drop.
                    if (this->jsonPanel && this->chestUi.PointerAction(id, isRight) == "button.drop_all" &&
                        addr >= ui::kInvAddrChest && validSlot(addr)) {
                        if (!host.dispatchSlotClick(addr, isRight, event.shift))
                            live->Inventory().DropSlot(addr, true);
                        continue;
                    }
                    if (id == "close") {
                        this->closeClicked = true;
                        break;
                    }
                    if (this->jsonPanel && !isRight && this->chestUi.PressWidget(id))
                        continue;
                    if (this->jsonPanel && !isRight && id.starts_with("one:")) {
                        const int source = ui::InventoryAddrFromId(id.substr(4));
                        if (validSlot(source) && !host.dispatchSlotClick(source, false, false))
                            live->Inventory().AutoPlaceOne(source);
                        continue;
                    }
                    if (validSlot(addr)) {
                        // Pickup/quick-move is immediate; a held stack can
                        // start a distribution gesture, committed on release.
                        if (!live->GetInventory().cursor.Empty() && !event.shift) {
                            this->dragButton = button;
                            this->dragSlots.assign(1, addr);
                        } else {
                            click(addr, isRight, event.shift);
                        }
                    } else if (addr < 0 && outside(x, y)) {
                        live->Inventory().DropCursor(!isRight);
                    }
                } else if (this->dragButton == button) {
                    // Only visited slots belong to a drag. A press/release in
                    // one frame remains a click at the original press slot.
                    if (this->dragSlots.size() >= 2)
                        live->Inventory().Spread(this->dragSlots, isRight ? 1 : 0);
                    else if (this->dragSlots.size() == 1)
                        click(this->dragSlots.front(), isRight, false);
                    this->dragButton = 0;
                    this->dragSlots.clear();
                }
                this->signature.clear();
            }
            this->hoverId = hit(gx, gy);
            this->hoverAddr = ui::InventoryAddrFromId(this->hoverId);
            if (this->dragButton != 0) {
                const bool held = this->dragButton == 1 ? left : right;
                if (held) {
                    addDragSlot(this->hoverAddr);
                    this->signature.clear();
                } else {
                    // Focus loss clears pressed buttons without emitting a
                    // release; abandon, rather than commit, that drag.
                    this->dragButton = 0;
                    this->dragSlots.clear();
                    this->signature.clear();
                }
            }
            this->leftDown = left;
            this->rightDown = right;
            return;
        }
        if (scrollCaptured) {
            this->leftDown = left;
            this->rightDown = right;
            return;
        }
        const bool acceptsPointer = AcceptsPointer(now, v.javaEdition);
        const bool leftEdge = left && !this->leftDown, rightEdge = right && !this->rightDown;
        if (live && acceptsPointer) {
            if (this->jsonPanel && this->dragButton == 0 && (leftEdge || rightEdge))
                this->chestUi.PointerAction(this->hoverId, !leftEdge);
            const bool slotTarget = this->hoverAddr >= 0 && this->hoverAddr != ui::kInvAddrOutput;
            if (this->dragButton == 0 && (leftEdge || rightEdge) && !v.cursor.Empty() && slotTarget &&
                !host.input.IsKeyDown(Key::Shift)) {
                this->dragButton = leftEdge ? 1 : 2;
                this->dragSlots.assign(1, this->hoverAddr);
                this->signature.clear();
            } else if (leftEdge || rightEdge) {
                const int px = ui::InventoryPanelX(v, guiW), panelH = ui::InventoryPanelH(v),
                          py = (guiH - panelH) / 2;
                const bool outside =
                    this->jsonPanel
                        ? gx < this->panel[0] || gy < this->panel[1] ||
                              gx > this->panel[0] + this->panel[2] || gy > this->panel[1] + this->panel[3]
                        : gx < px || gy < py || gx > px + ui::InventoryPanelW(v) || gy > py + panelH;
                const bool isRight = !leftEdge;
                const bool overBook = v.bookOpen && gx >= (guiW - 147) / 2 - 86 && gx < (guiW - 147) / 2 + 61;
                if (v.javaKind == ui::kJavaAnvil)
                    live->javaScreens.SetAnvilFocus(this->hoverId == "af"); // GuiTextField.mouseClicked
                const bool leftButton = leftEdge;
                if (this->hoverId == "close") {
                    this->closeClicked = true;
                } else if (leftButton && this->hoverId.starts_with("menu:")) {
                    if (this->hoverId == "menu:back")
                        --menuPage;
                    else if (this->hoverId == "menu:more")
                        ++menuPage;
                    else if (this->hoverId == "menu:previous")
                        live->javaScreens.MenuButton(v.java.window, 1, {});
                    else if (this->hoverId == "menu:next")
                        live->javaScreens.MenuButton(v.java.window, 2, {});
                    else if (this->hoverId == "menu:take")
                        live->javaScreens.MenuButton(v.java.window, 3, {});
                    else if (this->hoverId.starts_with("menu:choice:")) {
                        const int index = std::atoi(this->hoverId.c_str() + 12);
                        const auto& choices = v.java.controls.choices;
                        if (index >= 0 && size_t(index) < choices.size())
                            live->javaScreens.MenuButton(v.java.window, index, choices[index].id);
                    }
                } else if (this->jsonPanel && leftButton && this->chestUi.PressWidget(this->hoverId)) {
                } else if (v.javaKind == ui::kJavaEnchanting && this->hoverId.size() == 3 &&
                           this->hoverId.starts_with("en")) {
                    live->javaScreens.Enchant(this->hoverId[2] - '0');
                } else if (v.javaKind == ui::kJavaBeacon && leftButton && this->hoverId == "bc") {
                    live->javaScreens.ConfirmBeacon();
                } else if (v.javaKind == ui::kJavaBeacon && leftButton && this->hoverId == "bx") {
                    live->javaScreens.CancelBeacon();
                } else if (v.javaKind == ui::kJavaBeacon && leftButton && this->hoverId.size() > 2 &&
                           this->hoverId.starts_with("bb")) {
                    live->javaScreens.SelectBeaconEffect(std::atoi(this->hoverId.c_str() + 2));
                } else if (v.javaKind == ui::kJavaVillager && leftButton &&
                           (this->hoverId == "tn" || this->hoverId == "tp")) {
                    live->javaScreens.ChangeTrade(this->hoverId == "tn" ? 1 : -1);
                } else if (v.javaKind >= 0 &&
                           (this->hoverId == "af" || this->hoverId == "tb" || this->hoverId == "ts" ||
                            this->hoverId == "tr" || this->hoverId == "tx" ||
                            this->hoverId.starts_with("en") || this->hoverId.starts_with("bb") ||
                            this->hoverId == "bc" || this->hoverId == "bx")) {
                } else if (bookAllowed && this->hoverId == "rb") {
                    this->book = !this->book;
                    if (v.java1201)
                        live->javaScreens.SetRecipeBookOpen(this->book);

                    this->recipeAt = {};
                } else if (v.bookOpen && this->hoverId == "rp") {
                    this->bookPage--;
                } else if (v.bookOpen && this->hoverId == "rn") {
                    this->bookPage++;
                } else if (v.bookOpen && this->hoverId.size() > 1 && this->hoverId[0] == 'r' &&
                           std::isdigit(static_cast<unsigned char>(this->hoverId[1]))) {
                    const size_t n = static_cast<size_t>(std::atoi(this->hoverId.c_str() + 1));
                    if (n < v.recipes.size())
                        live->Inventory().FillRecipe(v.recipes[n].index);
                } else if (this->hoverAddr >= 0) {
                    if (!host.dispatchSlotClick(this->hoverAddr, isRight, host.input.IsKeyDown(Key::Shift))) {
                        if (host.input.IsKeyDown(Key::Shift))
                            live->Inventory().ShiftClick(this->hoverAddr);
                        else
                            live->Inventory().ClickSlot(this->hoverAddr, isRight);
                    }
                } else if (outside && !overBook) {
                    live->Inventory().DropCursor(!isRight);
                }
                this->signature.clear();
            }
            if (this->dragButton != 0) {
                const bool held = this->dragButton == 1 ? left : right;
                if (held) {
                    if (slotTarget &&
                        std::ranges::find(this->dragSlots, this->hoverAddr) == this->dragSlots.end()) {
                        this->dragSlots.push_back(this->hoverAddr);
                        this->signature.clear();
                    }
                } else {
                    if (this->dragSlots.size() >= 2)
                        live->Inventory().Spread(this->dragSlots, this->dragButton == 2 ? 1 : 0);
                    else if (this->dragSlots.size() == 1)
                        live->Inventory().ClickSlot(this->dragSlots[0], this->dragButton == 2);
                    this->dragButton = 0;
                    this->dragSlots.clear();
                    this->signature.clear();
                }
            }
        } else if (!left && !right) {
            this->dragButton = 0;
            this->dragSlots.clear();
        }
        this->leftDown = left;
        this->rightDown = right;
    }

    void InventoryScreen::Open(TimePoint now) {
        this->chestUi.ResetInteraction();
        host.screens.Open(*this);
        this->openedAt = now;
        this->picked = -1;
        this->dragButton = 0;
        this->dragSlots.clear();
        this->leftDown = host.input.IsMouseDown(Mouse::Left);
        this->rightDown = host.input.IsMouseDown(Mouse::Right);
        host.inputManager.TakeGuiButtons();
        this->signature.clear();
        host.inputManager.TakeTyped();
        host.input.SetTextMode(true);
        screen::CenterCursorForGui(host);
    }

}
