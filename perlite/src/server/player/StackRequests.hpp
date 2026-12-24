#pragma once
#include "protocol/Packets.hpp"

#include <random>
#include <span>

namespace perlin::server {
    class ContainerWindows;
    class DroppedItems;
    class PlayerList;
    class PluginEvents;
    class Session;
    class TickRate;
    struct ItemStack;
    struct RequestResult;

    // Moves, crafts and drops items as the client's inventory screens ask, or refuses and shows the
    // client what it really has.
    class StackRequests {
    public:
        StackRequests(const TickRate& rate, const PlayerList& players, ContainerWindows& windows,
                      DroppedItems& items, PluginEvents& events);

        void Handle(Session& who, std::span<const proto::ItemStackRequest> requests);

    private:
        // What a batch of requests changed beyond the slots that the answers name.
        struct Changes {
            bool armor = false, container = false, refresh = false;
        };
        proto::ItemStackResponsesEntry Answer(Session& who, const proto::ItemStackRequest& request,
                                              Changes& changes);
        bool DropAllowed(Session& who, const RequestResult& result);
        // The experience for what was taken out of a furnace.
        void RewardSmelting(Session& who, const ItemStack& before);

        const TickRate& rate;
        const PlayerList& players;
        ContainerWindows& windows;
        DroppedItems& items;
        PluginEvents& events;
        std::mt19937 rng{std::random_device{}()};
    };
}
