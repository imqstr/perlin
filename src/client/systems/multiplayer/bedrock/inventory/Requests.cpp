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
    namespace {
        constexpr size_t kMaxQueuedActions = 256;
        constexpr auto kRequestTimeout = std::chrono::milliseconds(1500);

        void ClearPredictedStackId(proto::ItemV4& item) {
            if (item.hasStackId && item.stackId.value_or(0) <= 0) {
                item.hasStackId = false;
                item.stackId.reset();
            }
        }
    }

    bedrock::InventoryState::InventoryState(GameSession& owner) : game(owner) {}

    using namespace proto;
    using namespace bedrock::actions;
    using inventory::SameRaw;
    using inventory::SameStack;

    void bedrock::InventoryState::SetChestSizeLocked(int size) {
        size = std::clamp(size, 0, inventory::kMaxContainerSlots);
        const auto capacity = static_cast<size_t>(std::max(size, inventory::kChestCount));
        auto& view = game.inventory;
        const int oldSize = view.chestSlots;
        for (int c = size; c < oldSize; ++c)
            ++itemSlotRevisions[inventory::kChest0 + c];
        chestRaw.resize(capacity);
        view.chest.resize(capacity);
        if (size < oldSize) {
            std::fill(chestRaw.begin() + size, chestRaw.end(), ItemV4{});
            std::fill(view.chest.begin() + size, view.chest.end(), session::ItemStackInfo{});
        }
        view.chestSlots = size;
    }

    session::ItemStackInfo& bedrock::InventoryState::InfoLocked(int a) {
        auto& slots = game.inventory;

        if (a < inventory::kHotbarCount)
            return slots.hotbar[a];
        if (a < inventory::kInventoryCount)
            return slots.main[a - inventory::kHotbarCount];
        if (a < inventory::kOffhand)
            return slots.armor[a - inventory::kArmor0];
        if (a == inventory::kOffhand)
            return slots.offhand;
        if (a < inventory::kOutput)
            return slots.craft[a - inventory::kCraft0];
        if (a == inventory::kOutput)
            return slots.output;
        if (a >= inventory::kChest0 && a < inventory::kTotal)
            return slots.chest[a - inventory::kChest0];
        if (a >= inventory::kHorse0 && a < inventory::kChest0)
            return slots.horse[a - inventory::kHorse0];
        if (a >= inventory::kWork0)
            return slots.work[a - inventory::kWork0];
        return slots.cursor;
    }

    ItemV4& bedrock::InventoryState::RawLocked(int a) {
        if (a >= inventory::kChest0 && a < inventory::kTotal)
            return chestRaw[a - inventory::kChest0];
        if (a >= inventory::kHorse0 && a < inventory::kChest0)
            return horseRaw[a - inventory::kHorse0];
        return a < inventory::kInventoryCount ? inventoryRaw[a] : extraRaw[a - inventory::kInventoryCount];
    }

    int bedrock::InventoryState::WearableSwapSlotLocked(int heldAddress, bool creative) {
        const auto& held = RawLocked(heldAddress);
        const int slot = ArmorSlotOf(InfoLocked(heldAddress).name);
        if (slot < 0 || slot >= 4 || held.networkId == 0 || held.count == 0)
            return -1;

        const auto& worn = RawLocked(inventory::kArmor0 + slot);
        if (!inventory::WearableTransferAllowed(held.count, worn.count))
            return -1;
        const auto* heldNbt = NbtOf(held);
        const auto* wornNbt = NbtOf(worn);
        const auto wornInfo = wornNbt ? ParseItemNbt(*wornNbt) : ItemNbtInfo{};
        constexpr int curseOfBinding = 27;
        const bool bound = std::ranges::any_of(wornInfo.activeEnchants, [](const auto& enchant) {
            return enchant.first == curseOfBinding && enchant.second > 0;
        });
        if ((heldNbt && ParseItemNbt(*heldNbt).lockedInSlot) || wornInfo.lockedInSlot ||
            (!creative && bound) || (held.count == worn.count && SameStack(held, worn)))
            return -1;
        return slot;
    }

    const ItemV4& bedrock::InventoryState::InvSnapshot::Raw(int a) const {
        if (a >= inventory::kChest0)
            return chest[a - inventory::kChest0];
        if (a >= inventory::kHorse0)
            return horse[a - inventory::kHorse0];
        return a < inventory::kInventoryCount ? raw[a] : extra[a - inventory::kInventoryCount];
    }

    const GameSession::ItemStackInfo& bedrock::InventoryState::InvSnapshot::Info(int a) const {
        if (a < inventory::kHotbarCount)
            return view.hotbar[a];
        if (a < inventory::kInventoryCount)
            return view.main[a - inventory::kHotbarCount];
        if (a < inventory::kOffhand)
            return view.armor[a - inventory::kArmor0];
        if (a == inventory::kOffhand)
            return view.offhand;
        if (a < inventory::kOutput)
            return view.craft[a - inventory::kCraft0];
        if (a == inventory::kOutput)
            return view.output;
        if (a == inventory::kCursor)
            return view.cursor;
        if (a < inventory::kPlayerSlots)
            return view.work[a - inventory::kWork0];
        if (a < inventory::kChest0)
            return view.horse[a - inventory::kHorse0];
        return view.chest[a - inventory::kChest0];
    }

    bedrock::InventoryState::InvSnapshot bedrock::InventoryState::CaptureInventoryLocked() const {
        InvSnapshot snapshot;
        snapshot.view = game.inventory;
        std::copy(std::begin(inventoryRaw), std::end(inventoryRaw), std::begin(snapshot.raw));
        std::copy(std::begin(extraRaw), std::end(extraRaw), std::begin(snapshot.extra));
        snapshot.chest = chestRaw;
        std::copy(std::begin(horseRaw), std::end(horseRaw), std::begin(snapshot.horse));
        snapshot.containerGeneration = containerGeneration;
        snapshot.stateRevision = itemStateRevision;
        snapshot.journal.revision = itemSlotRevisions;
        return snapshot;
    }

    void bedrock::InventoryState::RecordInventoryPredictionLocked(InvSnapshot& snapshot) {
        for (int a = 0; a < inventory::kChest0 + static_cast<int>(snapshot.chest.size()); ++a) {
            if (!SameRaw(snapshot.Raw(a), RawLocked(a)))
                snapshot.journal.Record(a, itemSlotRevisions[a]);
        }
    }

    void bedrock::InventoryState::RollbackInventoryLocked(const InvSnapshot& snapshot) {
        if (snapshot.stateRevision != itemStateRevision)
            return;
        bool craftChanged = false;
        const auto sharedSlots = std::min(chestRaw.size(), snapshot.chest.size());
        for (int a = 0; a < inventory::kChest0 + static_cast<int>(sharedSlots); ++a) {
            if (a >= inventory::kCraft0 && snapshot.containerGeneration != containerGeneration)
                continue;
            if (!snapshot.journal.Owns(a, itemSlotRevisions[a]))
                continue;
            RawLocked(a) = snapshot.Raw(a);
            InfoLocked(a) = snapshot.Info(a);
            ++itemSlotRevisions[a];
            craftChanged |= game.IsCraftAddr(a) || a == inventory::kOutput;
        }
        if (craftChanged)
            RecomputeOutputLocked();
    }

    void bedrock::InventoryState::ForgetInventoryRequestsLocked(bool rollback) {
        if (rollback) {
            for (const auto& [id, snapshot] : snapshots)
                RollbackInventoryLocked(snapshot);
        }
        snapshots.clear();
        inFlight.clear();
        summaries.clear();
        queue.clear();
        legacyDrops.clear();
    }

    bool bedrock::InventoryState::Busy() const {
        std::lock_guard lock(game.statusMutex);
        return !inFlight.empty() || !queue.empty();
    }

    void bedrock::InventoryState::Enqueue(std::function<bool(ItemStackRequest&)> op) {
        {
            std::lock_guard lock(game.statusMutex);
            // Bound the backlog when a server stops acknowledging clicks.
            if (queue.size() >= kMaxQueuedActions)
                return;
            queue.push_back(std::move(op));
        }
        game.PumpInventory();
    }

    void bedrock::InventoryState::Pump() {
        // The outer pump processes synchronous acknowledgements after game.Send
        // returns. Reentrant or concurrent dispatch must not send recursively.
        if (pumping.test_and_set(std::memory_order_acquire))
            return;
        struct PumpGuard {
            std::atomic_flag& active;
            ~PumpGuard() {
                active.clear(std::memory_order_release);
            }
        } guard{pumping};
        while (!game.worldState.IsEmbeddedPaused()) {
            ItemStackRequestPacket pkt;
            InventoryTransactionPacket legacyPacket;
            std::optional<InvSnapshot> legacyPrediction;
            bool send = false, close = false, legacy = false;
            int32_t requestId = 0;
            {
                std::lock_guard lock(game.statusMutex);
                if (inFlight.empty() && queue.empty() && !closeWanted)
                    return;
                // Pausing stops dispatch, but pending requests age in real time.
                const auto now = std::chrono::steady_clock::now();
                if (!inFlight.empty()) {
                    if (now - inFlight.begin()->second < kRequestTimeout)
                        return;
                    // The server may have applied an unacknowledged request.
                    // Revert only still-owned predictions and abandon dependent
                    // clicks instead of replaying them against unknown IDs.
                    Log("inventory", "request {} timed out; discarding dependent inventory actions",
                        inFlight.begin()->first);
                    ForgetInventoryRequestsLocked(true);
                }
                if (queue.empty()) {
                    if (!closeWanted)
                        return;
                    closeWanted = false;
                    close = true;
                } else {
                    auto op = std::move(queue.front());
                    queue.pop_front();
                    ItemStackRequest r;
                    r.requestId = nextStackRequestId;
                    // Client stack requests use descending negative odd IDs.
                    nextStackRequestId -= 2;
                    r.cause = static_cast<ItemStackRequestCause>(-1);
                    InvSnapshot snapshot = CaptureInventoryLocked();
                    legacyDrops.clear();
                    const bool valid = op(r) && !r.actions.empty();
                    RecordInventoryPredictionLocked(snapshot);
                    if (!valid) {
                        RollbackInventoryLocked(snapshot);
                        legacyDrops.clear();
                        continue;
                    }
                    if (legacyInventory) {
                        if (!BuildLegacyInventoryLocked(snapshot, legacyPacket)) {
                            RollbackInventoryLocked(snapshot);
                            legacyDrops.clear();
                            continue;
                        }
                        legacyPrediction = std::move(snapshot);
                        legacy = true;
                    } else {
                        requestId = r.requestId;
                        if (PERLIN_ENV("PERLIN_INV_DEBUG")) {
                            Log("inventory", "send request {} ({} actions)", requestId, r.actions.size());
                        }
                        snapshots.emplace(requestId, std::move(snapshot));
                        inFlight.emplace(requestId, now);
                        pkt.requests.push_back(std::move(r));
                        send = true;
                    }
                }
            }
            if (close) {
                SendCloseNow();
                return;
            }
            if (legacy) {
                if (!game.Send(legacyPacket)) {
                    std::lock_guard lock(game.statusMutex);
                    RollbackInventoryLocked(*legacyPrediction);
                    queue.clear();
                }
                continue;
            }
            if (send && !game.Send(pkt)) {
                std::lock_guard lock(game.statusMutex);
                if (auto it = snapshots.find(requestId); it != snapshots.end()) {
                    RollbackInventoryLocked(it->second);
                    snapshots.erase(it);
                }
                inFlight.erase(requestId);
                queue.clear();
            }
        }
    }

    bool bedrock::InventoryState::BuildLegacyInventoryLocked(const InvSnapshot& before,
                                                             InventoryTransactionPacket& pkt) {
        pkt.transaction.transactionType = TransactionTransactionType::Normal;
        const auto place = [&](int a, int& window, int& slot) {
            slot = a;
            if (a < inventory::kInventoryCount) {
                window = static_cast<int>(WindowID::Inventory);
                return true;
            }
            if (a >= inventory::kArmor0 && a < inventory::kOffhand) {
                window = static_cast<int>(WindowID::Armor);
                slot = a - inventory::kArmor0;
                return true;
            }
            if (a == inventory::kOffhand) {
                window = static_cast<int>(WindowID::Offhand);
                slot = 0;
                return true;
            }
            if (a == inventory::kCursor) {
                window = static_cast<int>(WindowID::Ui);
                slot = 0;
                return true;
            }
            if (a >= inventory::kCraft0 && a < inventory::kOutput) {
                window = static_cast<int>(WindowID::Ui);
                slot = inventory::kPersonalGridSlot + a - inventory::kCraft0;
                return true;
            }
            if (a >= inventory::kWork0 && a < inventory::kPlayerSlots) {
                window = static_cast<int>(WindowID::Ui);
                slot = inventory::kWorkbenchGridSlot + a - inventory::kWork0;
                return true;
            }
            if (a >= inventory::kChest0 && a < inventory::kTotal && chestWindow >= 0) {
                window = chestWindow;
                slot = a - inventory::kChest0;
                return true;
            }
            if (a >= inventory::kHorse0 && a < inventory::kChest0 && horseWindow >= 0) {
                window = horseWindow;
                slot = a - inventory::kHorse0;
                return true;
            }
            return false;
        };
        const auto same = [](const ItemV4& x, const ItemV4& y) {
            return x.count == y.count && SameStack(x, y);
        };
        for (int a = 0; a < inventory::kChest0 + static_cast<int>(before.chest.size()); ++a) {
            if (a == inventory::kOutput)
                continue;
            const ItemV4& was = before.Raw(a);
            ItemV4 now = RawLocked(a);
            if (same(was, now))
                continue;
            int window = 0, slot = 0;
            if (!place(a, window, slot))
                return false;
            ClearPredictedStackId(now);
            TransactionActionsEntry e;
            e.sourceType = TransactionActionsEntrySourceType::Container;
            e.windowId = static_cast<int8_t>(window);
            e.slot = static_cast<uint32_t>(slot);
            e.oldItem = was;
            ClearPredictedStackId(e.oldItem);
            e.newItem = now;
            pkt.transaction.actions.push_back(std::move(e));
        }
        for (ItemV4& dropped : legacyDrops) {
            ClearPredictedStackId(dropped);
            TransactionActionsEntry w;
            w.sourceType = TransactionActionsEntrySourceType::WorldInteraction;
            w.flags = 0u;
            w.slot = 0;
            w.oldItem = ItemV4{};
            w.newItem = std::move(dropped);
            pkt.transaction.actions.push_back(std::move(w));
        }
        legacyDrops.clear();
        return !pkt.transaction.actions.empty();
    }

}
