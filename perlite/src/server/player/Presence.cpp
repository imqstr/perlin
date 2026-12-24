#include "server/player/Presence.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/player/PlayerList.hpp"
#include "world/container/ContainerWindows.hpp"

#include <cstdio>

namespace perlin::server {
    Presence::Presence(const PlayerList& players, Dimensions& dimensions, DroppedItems& items,
                       ActorWorlds& actors, ContainerWindows& windows, const GameRules& rules,
                       const Weather& weather, PluginEvents& events)
        : players(players), dimensions(dimensions), items(items), actors(actors), windows(windows),
          rules(rules), weather(weather), events(events) {}

    // The player and those already in the dimension see each other, and the player sees what is there.
    void Presence::ShowAll(Session& to) {
        for (Session* other : players.In(to.DimensionId())) {
            if (other == &to)
                continue;
            other->ShowPlayer(to);
            to.ShowPlayer(*other);
            other->ShowArmor(to);
            to.ShowArmor(*other);
        }
        items.Show(to);
        actors.In(to.DimensionId()).Show(to);
        to.SendWeather(weather.Raining(), weather.Thundering());
        for (const auto& [name, rule] : rules.All())
            to.SendGameRule(name, rule.boolean, rule.value);
    }

    void Presence::Join(Session& who) {
        char place[96];
        std::snprintf(place, sizeof place, "(%.1f, %.1f, %.1f)", who.X(), who.Y(), who.Z());
        std::string address = who.Conn().Describe();
        if (const size_t space = address.find(' '); space != std::string::npos)
            address.erase(0, space + 1);
        Log("perlite", "{}[/{}] logged in with entity id {} at {}", who.Name(), address, who.Id(), place);
        Log("perlite", "{} joined the game", who.Name());
        who.ShowArmor(who);
        ShowAll(who);
        events.Joined(who);
        for (Session* s : players.InGame())
            s->SendRaw("§e" + who.Name() + " joined the game");
    }

    void Presence::Leave(Session& who) {
        Log("perlite", "{} lost connection: {}", who.Name(), who.LeaveReason());
        Log("perlite", "{} left the game", who.Name());
        windows.Close(who);
        for (Session* other : players.In(who.DimensionId()))
            if (other != &who)
                other->HidePlayer(who);
        events.Left(who);
        for (Session* other : players.InGame())
            if (other != &who)
                other->SendRaw("§e" + who.Name() + " left the game");
    }

    void Presence::Move(Session& who, int dimension, double x, double y, double z) {
        const int from = who.DimensionId();
        if (dimension == from) {
            who.Teleport(x, y, z);
            return;
        }
        if (!dimensions.Valid(dimension))
            return;
        windows.Close(who);
        for (Session* other : players.In(from))
            if (other != &who) {
                other->HidePlayer(who);
                who.HidePlayer(*other);
            }
        items.Hide(who);
        actors.In(from).Hide(who);
        dimensions.World(dimension);
        who.SwitchDimension(dimension, x, y, z);
        ShowAll(who);
        events.DimensionChange(who, from, dimension);
        static constexpr const char* kNames[] = {"overworld", "the_nether", "the_end", "custom dimension"};
        Log("perlite", "{} went to the {}", who.Name(), kNames[dimension]);
    }
}
