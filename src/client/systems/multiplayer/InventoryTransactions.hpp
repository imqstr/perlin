#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include "client/systems/multiplayer/InventorySlots.hpp"

namespace perlin::inventory {
    template <class Extra> inline bool SameExtra(const Extra& a, const Extra& b) {
        return a.hasNbt == b.hasNbt && a.canPlaceOn == b.canPlaceOn && a.canDestroy == b.canDestroy &&
               a.nbt.has_value() == b.nbt.has_value() &&
               (!a.nbt || (a.nbt->version == b.nbt->version && a.nbt->nbt.bytes == b.nbt->nbt.bytes));
    }

    inline bool SameStack(const proto::ItemV4& a, const proto::ItemV4& b) {
        if (a.networkId != b.networkId || a.metadata != b.metadata || a.blockRuntimeId != b.blockRuntimeId)
            return false;
        if (a.extra.index() != b.extra.index()) {
            const auto emptyExtra = [](const proto::ItemV4& item) {
                if (std::holds_alternative<std::monostate>(item.extra))
                    return true;
                const auto* x = std::get_if<proto::ItemExtraDataWithoutBlockingTick>(&item.extra);
                return x && !x->nbt && x->canPlaceOn.empty() && x->canDestroy.empty();
            };
            return emptyExtra(a) && emptyExtra(b);
        }
        if (const auto* x = std::get_if<proto::ItemExtraDataWithBlockingTick>(&a.extra)) {
            const auto& y = std::get<proto::ItemExtraDataWithBlockingTick>(b.extra);
            return SameExtra(*x, y) && x->blockingTick == y.blockingTick;
        }
        if (const auto* x = std::get_if<proto::ItemExtraDataWithoutBlockingTick>(&a.extra))
            return SameExtra(*x, std::get<proto::ItemExtraDataWithoutBlockingTick>(b.extra));
        return true;
    }

    inline bool SameRaw(const proto::ItemV4& a, const proto::ItemV4& b) {
        return a.count == b.count && a.hasStackId == b.hasStackId && a.stackId == b.stackId &&
               SameStack(a, b);
    }

    // A rejected optimistic action owns only the slots that it changed, and
    // only until a newer write (including a byte-identical server correction).
    template <std::size_t N> struct PredictionJournal {
        std::bitset<N> changed;
        std::array<uint64_t, N> revision{};
        void Record(std::size_t slot, uint64_t& current) {
            changed.set(slot);
            revision[slot] = ++current;
        }
        bool Owns(std::size_t slot, uint64_t current) const {
            return changed.test(slot) && revision[slot] == current;
        }
    };

    constexpr int SlotCapacity(int address, int itemCapacity) {
        if ((address >= kArmor0 && address < kOffhand) || address == kHorse0 || address == kHorse0 + 1)
            return 1;
        return std::clamp(itemCapacity, 1, 255);
    }

    constexpr int TransferCount(int requested, int sourceCount, int destinationCount,
                                int destinationCapacity) {
        return std::max(
            0, std::min({requested, sourceCount, 255, std::max(0, destinationCapacity - destinationCount)}));
    }

    // Equip one item into an empty armor slot. A stack of wearable heads can
    // leave a remainder in the hand; never replace occupied armor with a stack.
    constexpr bool WearableTransferAllowed(int heldCount, int wornCount) {
        return heldCount > 0 && (heldCount == 1 || wornCount == 0);
    }
}
