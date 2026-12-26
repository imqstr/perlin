#pragma once
#include "client/systems/multiplayer/session/InventoryActions.hpp"
#include "client/systems/multiplayer/InventoryTransactions.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"
#include "client/systems/multiplayer/ItemCooldowns.hpp"
#include "client/systems/multiplayer/RecipeUnlocks.hpp"
#include <array>
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace perlin::bedrock {
    class GameSession;

    struct InventoryState final : public session::InventoryActions {
        explicit InventoryState(GameSession& game);
        void ResetRevisions();

        bool legacyInventory = false;
        std::vector<proto::ItemV4> legacyDrops;

        proto::ItemV4 inventoryRaw[inventory::kInventoryCount];
        proto::ItemV4 extraRaw[inventory::kExtraCount];
        proto::ItemV4 horseRaw[inventory::kHorseCount];
        int horseWindow = -1;
        std::vector<proto::ItemV4> chestRaw = std::vector<proto::ItemV4>(inventory::kChestCount);
        void SetChestSize(int size);
        // Contents a server sent for a container window before (or between) its ContainerOpen.
        // Some servers send InventoryContent first; the open would otherwise wipe it.
        struct PendingWindow {
            std::map<int, proto::ItemV4> slots;
            int size = 0;
            bool whole = false;
            std::chrono::steady_clock::time_point at;
        };
        std::map<int, PendingWindow> pendingWindows;
        void ApplyPendingWindow();
        int chestWindow = -1;
        proto::ContainerSlotType chestSlotType = proto::ContainerSlotType::Container;
        // A shulker box holds anything but a shulker box.
        bool Refuses(int address, const session::ItemStackInfo& item) const;
        // Session of the open 26.70 virtual container (VirtualContainerOpen), closed with
        // VirtualContainerClose instead of ContainerClose; set when the server asked to close it.
        std::optional<uint64_t> virtualContainerSession;
        bool virtualCloseRequested = false;
        std::chrono::steady_clock::time_point serverAt[inventory::kInventoryCount]{};
        struct RecipeIngredientInfo {
            bool Matches(const session::ItemStackInfo& item) const;
            bool empty = true;
            std::string name, tag;
            int meta = 0;
        };
        struct RecipeInfo {
            bool shaped = false;
            bool alwaysUnlocked = true;
            std::string id;
            int w = 0, h = 0;
            std::vector<RecipeIngredientInfo> in;
            proto::ItemV4 out;
            session::ItemStackInfo outInfo;
            uint32_t netId = 0;
        };
        std::vector<RecipeInfo> recipes;
        perlin::recipes::Unlocks recipeUnlocks;

        std::map<int32_t, std::string> summaries;
        struct InvSnapshot {
            session::InventoryView view;
            proto::ItemV4 raw[inventory::kInventoryCount];
            proto::ItemV4 extra[inventory::kExtraCount];
            std::vector<proto::ItemV4> chest;
            proto::ItemV4 horse[inventory::kHorseCount];
            uint64_t containerGeneration = 0, stateRevision = 0;
            perlin::inventory::PredictionJournal<inventory::kTotal> journal;
            const proto::ItemV4& Raw(int address) const;
            const session::ItemStackInfo& Info(int address) const;
        };
        uint64_t containerGeneration = 0;

        std::map<int32_t, InvSnapshot> snapshots;
        // Authoritative write generations distinguish even byte-identical
        // corrections from unrelated slot/category updates during a send.
        uint64_t itemStateRevision = 0;
        std::array<uint64_t, inventory::kTotal> itemSlotRevisions{};
        std::map<std::string, uint64_t, std::less<>> itemCooldownRevisions;

        int craftedRecipe = -1;
        bool pumping = false;
        using Action = std::function<bool(proto::ItemStackRequest&)>;
        struct QueuedAction {
            Action run;
            bool joins = false; // sent in the same packet as the action before it
            bool drag = false;  // starts a stack split over several slots
        };
        std::deque<QueuedAction> queue;
        bool closeWanted = false;
        std::map<int32_t, std::chrono::steady_clock::time_point> inFlight;

        bool serverClosedInventory = false;
        bool horseJustOpened = false;
        int inventoryWindow = 0;
        proto::WindowType inventoryWindowType = proto::WindowType::Inventory;
        proto::WindowType serverCloseWindowType = proto::WindowType::None;
        std::optional<std::chrono::steady_clock::time_point> ownInventoryAskedAt;
        static constexpr int32_t kFirstStackRequestId = -3;
        int32_t nextStackRequestId = kFirstStackRequestId;

        std::map<int, std::string> itemNames;
        void SeedVanillaItemNames();
        void RegisterItemNames(std::span<const proto::ItemstatesEntry> entries);

        std::map<uint32_t, proto::ItemV4> creativeRaw;
        std::map<uint64_t, proto::ItemV4> droppedRaw;

        struct InventoryMover;
        void StackAddress(proto::StackRequestSlotInfo& slot, int address, const proto::ItemV4& raw);
        session::ItemStackInfo ConvertItemStack(const proto::ItemV4& raw);
        void StoreInventoryItems(proto::WindowIDVarint window,
                                 const std::optional<proto::FullContainerName>& container, int firstSlot,
                                 std::span<const proto::ItemV4> items, bool whole);
        bool RecipeBookUsesUnlocks() const;
        bool RecipeOutputUnlocked(const RecipeInfo& recipe) const;
        InvSnapshot CaptureInventory() const;
        void RecordInventoryPrediction(InvSnapshot& snapshot);
        void RollbackInventory(const InvSnapshot& snapshot);
        // Requests sent together build on each other: refusing one takes back every later one too.
        void RollbackRequests(int32_t refused);
        void ForgetInventoryRequests(bool rollback);
        bool BuildLegacyInventory(const InvSnapshot& before, proto::InventoryTransactionPacket& packet);
        int WearableSwapSlot(int heldAddress, bool creative);
        void RecomputeOutput();
        session::ItemStackInfo& Info(int addr);
        proto::ItemV4& Raw(int addr);
        void Enqueue(Action action);
        void EnqueueDrag(std::vector<Action> transfers);
        struct SpreadPlan {
            std::vector<int> targets;
            int each = 0;
        };
        SpreadPlan PlanSpread(const std::vector<int>& slots, int mode);
        bool SpreadInto(const SpreadPlan& plan, size_t target, proto::ItemStackRequest& request);
        bool SendCloseNow();
        void ResetContainerState();
        bool ItemOnCooldown(const proto::ItemV4& item,
                            std::optional<itemcooldown::Type> action = std::nullopt) const;
        bool Open() override;
        bool OpenMount() override;
        bool Close() override;
        bool TakeServerClose() override;
        bool Busy() const override;
        bool NeedsStandstill() const override;
        void Pump() override;
        void FillRecipe(int index) override;
        uint32_t CreativeEntryFor(const session::ItemStackInfo& info) const;
        void CreativeClone(int addr) override;
        void CreativePlace(int addr) override;
        void CreativeTake(uint32_t entryId, int mode) override;
        void DestroyCursor() override;
        void DropCursor(bool whole) override;
        bool CanDrop(int slot);
        bool SendDropRequest(int slot, int count) override;
        bool SwapSlots(int a, int b) override;
        void DropSlot(int addr, bool whole) override;
        void ReturnCursor();
        session::FurnaceProgress Furnace() const override;
        void ClickSlot(int addr, bool right) override;
        void ShiftClick(int addr) override;
        void AutoPlaceOne(int addr) override;
        bool SelectHotbarSlot(int slot) override;
        void HotbarKey(int addr, int hotbar) override;
        void SwapOffhand(int addr) override;
        void SwapOffhand() override;
        void Spread(const std::vector<int>& slots, int mode) override;

    private:
        void SyncShieldItem();
        GameSession& game;
    };
}
