#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/view/ActorPackets.hpp"

namespace perlin::server::actor {
    inline void sendSpawns(SharedWrite<Outbox> outbox, Change<Shown> shown, ActorPackets packets,
                           Shared<Level> level) {
        const auto players = level->players();
        for (const auto actor : std::exchange(outbox->spawned, {})) {
            if (!packets.visible(actor)) {
                continue;
            }
            packets.show(players, actor);
            shown.put(actor, packets.shownNow(actor));
        }
    }

    inline void sendEvents(SharedWrite<Outbox> outbox, Shared<Level> level) {
        const auto players = level->players();
        for (const auto& event : outbox->events) {
            for (Session* player : players) {
                player->MobEvent(event.actor, event.event, 0);
            }
        }
        for (const auto& taken : outbox->taken) {
            for (Session* player : players) {
                player->TakeItem(taken.actor, taken.by);
            }
        }
        outbox->events.clear();
        outbox->taken.clear();
    }

    // Clients fly ballistic actors themselves, so those are only corrected every few ticks and when
    // they come to rest.
    inline void
    sendMoves(Query<ReadWrite<Shown>, Read<ActorId>, Read<Age>, Without<Dying>, Maybe<Ballistic>> actors,
              ActorPackets packets, Shared<Level> level) {
        constexpr int kCorrectEveryTicks = 5;
        const auto players = level->players();
        for (const auto [actor, shown, id, age] : actors.each()) {
            const auto* flight = actors.find<Ballistic>(actor);
            const bool due = !flight || flight->resting ||
                             (age.ticks + static_cast<int>(id.value)) % kCorrectEveryTicks == 0;
            if (!due || !packets.moved(actor, shown)) {
                continue;
            }
            if (!players.empty()) {
                const auto packet = packets.move(actor);
                for (Session* player : players) {
                    player->SendEncoded(packet);
                }
            }
            packets.notePose(actor, shown);
        }
    }

    inline void sendMotion(Query<Has<Pushed>, Without<Hidden>> pushed, Change<Pushed> pushes,
                           ActorPackets packets, Shared<Level> level) {
        const auto players = level->players();
        if (!players.empty()) {
            for (const auto [actor] : pushed.each()) {
                const auto packet = packets.motion(actor);
                for (Session* player : players) {
                    player->SendEncoded(packet);
                }
            }
        }
        pushes.clear();
    }

    inline void sendData(Query<ReadWrite<Shown>, Read<Definition>, Without<Dying, Ballistic>> actors,
                         ActorPackets packets, Shared<Level> level) {
        const auto players = level->players();
        for (const auto [actor, shown, definition] : actors.each()) {
            if (auto look = packets.look(actor); look != shown.look) {
                if (!players.empty()) {
                    const auto packet = packets.data(actor, look);
                    for (Session* player : players) {
                        player->SendEncoded(packet);
                    }
                }
                shown.look = std::move(look);
            }
            if (const int16_t held = packets.held(actor); held != shown.held) {
                for (Session* player : players) {
                    player->SendEncoded(packets.equipment(actor));
                }
                shown.held = held;
            }
        }
    }

    inline void sendHealth(Query<Has<HealthChanged>> changed, Change<HealthChanged> changes,
                           ActorPackets packets, Shared<Level> level) {
        const auto players = level->players();
        for (const auto [actor] : changed.each()) {
            for (Session* player : players) {
                player->SendEncoded(packets.health(actor));
            }
        }
        changes.clear();
    }

    // Clients take a whole item away when part of it is picked up, so the rest appears again.
    inline void resendItems(Query<Has<StackChanged>, Read<ActorId>> items, Change<StackChanged> changes,
                            ActorPackets packets, Shared<Level> level) {
        const auto players = level->players();
        for (const auto [item, id] : items.each()) {
            for (Session* player : players) {
                player->HideItem(id.value);
            }
            packets.show(players, item);
        }
        changes.clear();
    }

    inline void sendRemovals(SharedWrite<Outbox> outbox, Shared<Level> level) {
        const auto players = level->players();
        for (const uint64_t id : outbox->gone) {
            for (Session* player : players) {
                player->HideItem(id);
            }
        }
        outbox->gone.clear();
    }
}
