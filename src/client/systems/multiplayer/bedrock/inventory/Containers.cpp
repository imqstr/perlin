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
    session::FurnaceProgress bedrock::InventoryState::Furnace() const {
        session::FurnaceProgress out;
        int window = -1;
        int kind = -1;
        {
            std::lock_guard lock(game.statusMutex);
            window = chestWindow;
            kind = game.inventory.furnaceKind;
        }
        if (kind < 0 || window < 0)
            return out;
        std::lock_guard<std::mutex> lock(game.worldExtraMutex);
        const auto it = game.serverUi.windowData.find(window);
        if (it == game.serverUi.windowData.end())
            return out;
        enum FurnaceProperty : int { CookTicks = 0, RemainingFuelTicks = 1, TotalFuelTicks = 2 };
        const auto readProperty = [&](FurnaceProperty property) {
            const auto value = it->second.find(property);
            return value == it->second.end() ? 0 : value->second;
        };
        constexpr int kRegularFurnace = 0;
        const float cookDurationTicks = kind == kRegularFurnace ? 200.0f : 100.0f;
        out.cook = std::clamp(static_cast<float>(readProperty(CookTicks)) / cookDurationTicks, 0.0f, 1.0f);
        const int fuelDurationTicks = readProperty(TotalFuelTicks);
        out.burn = fuelDurationTicks > 0 ? std::clamp(static_cast<float>(readProperty(RemainingFuelTicks)) /
                                                          static_cast<float>(fuelDurationTicks),
                                                      0.0f, 1.0f)
                                         : 0.0f;
        return out;
    }

    bool bedrock::InventoryState::Open() {
        InteractPacket packet;
        packet.actionId = InteractPacketActionId::OpenInventory;
        packet.targetEntityId = game.motionState.runtimeId;
        packet.hasPosition = false;
        {
            std::lock_guard lock(game.statusMutex);
            ownInventoryAskedAt = std::chrono::steady_clock::now();
        }
        Log("inventory", "open (Interact OpenInventory, runtime id {})", game.motionState.runtimeId);
        return game.Send(packet);
    }

    bool bedrock::InventoryState::OpenMount() {
        const int64_t mountId = game.motionState.ridingUid.load();
        entity::Entity mount;
        if (mountId == 0 || !game.entities.FindUnique(mountId, mount))
            return false;
        InteractPacket packet;
        packet.actionId = InteractPacketActionId::OpenInventory;
        packet.targetEntityId = mount.runtimeId;
        packet.hasPosition = false;
        Log("inventory", "open mount inventory (target {})", mount.runtimeId);
        return game.Send(packet);
    }

    bool bedrock::InventoryState::Close() {
        ReturnCursor();
        {
            std::lock_guard lock(game.statusMutex);
            closeWanted = true;
        }
        game.PumpInventory();
        return true;
    }

    void bedrock::InventoryState::ResetContainerStateLocked() {
        auto& slots = game.inventory;

        ++containerGeneration;
        virtualContainerSession.reset();
        virtualCloseRequested = false;
        queue.clear();
        game.inventoryWindow = {};
        serverClosedInventory = false;
        horseJustOpened = false;
        closeWanted = false;
        inventoryWindow = 0;
        inventoryWindowType = WindowType::Inventory;
        serverCloseWindowType = WindowType::None;
        slots.horseOpen = false;
        horseWindow = -1;
        slots.chestOpen = false;
        slots.virtualContainer = false;
        slots.furnaceKind = -1;
        chestWindow = -1;
        pendingWindows.clear();
        SetChestSizeLocked(0);
        const int endAddress = inventory::kChest0 + static_cast<int>(slots.chest.size());
        for (int address = inventory::kWork0; address < endAddress; ++address) {
            InfoLocked(address) = {};
            RawLocked(address) = {};
            ++itemSlotRevisions[address];
        }
        slots.horseChestSlots = 0;
        RecomputeOutputLocked();
    }

    bool bedrock::InventoryState::SendCloseNow() {
        int window;
        std::optional<uint64_t> virtualSession;
        bool requested = false;
        {
            std::lock_guard lock(game.statusMutex);
            if (!game.inventoryWindow.open)
                return true;
            window = inventoryWindow;
            virtualSession = virtualContainerSession;
            requested = virtualCloseRequested;
            ResetContainerStateLocked();
        }
        if (virtualSession) {
            // A virtual container is closed by session: the client reports the close, or
            // confirms the one the server requested.
            VirtualContainerClosePacket closePacket;
            closePacket.sessionId = *virtualSession;
            closePacket.kind = requested ? VirtualContainerClosePacketKind::Confirmed
                                         : VirtualContainerClosePacketKind::Closed;
            closePacket.cause = requested ? VirtualContainerClosePacketCause::ServerRequested
                                          : VirtualContainerClosePacketCause::UserClosed;
            Log("inventory", "close virtual container {} (window {})", closePacket.sessionId, window);
            return game.Send(closePacket);
        }
        ContainerClosePacket packet;
        packet.windowId = static_cast<WindowID>(window);
        packet.windowType = WindowType::None;
        packet.server = false;
        Log("inventory", "close window {}", window);
        return game.Send(packet);
    }

    bool bedrock::InventoryState::TakeServerClose() {
        std::lock_guard lock(game.statusMutex);
        if (!serverClosedInventory || !game.inventoryWindow.open ||
            inventoryWindowType != serverCloseWindowType)
            return false;
        serverClosedInventory = false;
        return true;
    }
}
