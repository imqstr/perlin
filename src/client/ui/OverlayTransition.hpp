#pragma once
#include "client/ui/Scene.hpp"
#include <array>
#include <chrono>
#include <utility>

namespace perlin::ui {
    inline constexpr int kSlotDocument = 0, kSlotServer = 1, kSlotPlugin = 2, kSlotExit = 3, kSlotOverlay = 4;
    inline constexpr std::array<int, 4> kUiInputSlots{kSlotOverlay, kSlotPlugin, kSlotServer, kSlotDocument};
    inline constexpr std::array<int, 5> kUiDrawSlots{kSlotDocument, kSlotServer, kSlotPlugin, kSlotExit,
                                                     kSlotOverlay};

    // Connection screens can run without a HUD update, leaving the last world's
    // document and server controls cached beneath the overlay.
    constexpr bool SlotVisible(int slot, Theme overlay) {
        if (slot == kSlotOverlay || slot == kSlotPlugin)
            return true;
        return overlay != Theme::Loading && overlay != Theme::Download && overlay != Theme::Disconnect &&
               overlay != Theme::Title;
    }

    // An outgoing layer retains visuals only. The caller clears the previous
    // outgoing slot before moving the currently interactive document into it.
    template <class Slot> bool DetachOverlaySlot(Slot& active, Slot& exiting) {
        if (!active.current || exiting.current)
            return false;
        std::swap(active, exiting);
        return true;
    }
    struct ExitVisualLifetime {
        using Clock = std::chrono::steady_clock;
        Clock::time_point deadline{};
        bool Active(Clock::time_point now) const {
            return now < deadline;
        }
    };
}
