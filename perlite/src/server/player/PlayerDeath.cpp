#include "server/player/PlayerDeath.hpp"

#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/Config.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/WorldSpawn.hpp"
#include "server/player/BlockDigging.hpp"
#include "server/player/PlayerEffects.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/Presence.hpp"
#include "server/player/component/Air.hpp"
#include "server/player/component/CrossbowHeld.hpp"
#include "server/player/component/Dead.hpp"
#include "server/player/component/Experience.hpp"
#include "server/player/component/Food.hpp"
#include "server/player/component/Health.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/OnFire.hpp"
#include "server/player/component/SpawnPoint.hpp"
#include "server/player/component/Surroundings.hpp"
#include "util/Log.hpp"
#include "world/container/ContainerWindows.hpp"

#include <algorithm>
#include <cctype>

namespace perlin::server {
    namespace {
        // "minecraft:cave_spider" as "Cave Spider".
        std::string Readable(const std::string& id) {
            std::string name = id.starts_with("minecraft:") ? id.substr(10) : id;
            if (name == "zombie_pigman")
                name = "zombified_piglin";
            if (name == "evocation_illager")
                name = "evoker";
            if (name.ends_with("_v2"))
                name.resize(name.size() - 3);
            bool first = true;
            for (char& c : name) {
                if (c == '_')
                    c = ' ';
                else if (first)
                    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                first = c == ' ';
            }
            return name;
        }

        // How it ended. `by` is empty when nobody did it.
        std::string Story(DamageCause cause, const std::string& by) {
            const auto from = [&](const char* unknown) {
                return by.empty() ? std::string(unknown) : by;
            };
            switch (cause) {
            case DamageCause::Mob:
                return "was slain by " + from("a mob");
            case DamageCause::Player:
                return "was slain by " + by;
            case DamageCause::Projectile:
                return "was shot by " + from("an arrow");
            case DamageCause::Explosion:
                return by.empty() ? "blew up" : "was blown up by " + by;
            case DamageCause::Fall:
                return "fell from a high place";
            case DamageCause::Void:
                return "fell out of the world";
            case DamageCause::Lava:
                return "tried to swim in lava";
            case DamageCause::Fire:
                return "went up in flames";
            case DamageCause::Burning:
                return "burned to death";
            case DamageCause::Drowning:
                return "drowned";
            case DamageCause::Starving:
                return "starved to death";
            case DamageCause::Suffocation:
                return "suffocated in a wall";
            case DamageCause::Cactus:
                return "was pricked to death";
            case DamageCause::Magma:
                return "discovered the floor was lava";
            case DamageCause::BerryBush:
                return "was poked to death by a sweet berry bush";
            case DamageCause::Wither:
                return "withered away";
            case DamageCause::Magic:
            case DamageCause::Poison:
                return "was killed by magic";
            case DamageCause::FallingBlock:
                return "was squashed by a falling block";
            default:
                return "died";
            }
        }
    }

    PlayerDeath::PlayerDeath(const ServerConfig& config, const GameRules& rules, PlayerList& players,
                             PluginEvents& events, ContainerWindows& windows, DroppedItems& items,
                             ActorWorlds& actors, const WorldSpawn& spawn, PlayerEffects& effects,
                             BlockDigging& digging, Presence& presence)
        : config(config), rules(rules), players(players), events(events), windows(windows), items(items),
          actors(actors), spawn(spawn), effects(effects), digging(digging), presence(presence) {}

    void PlayerDeath::Die(Session& who, DamageCause cause, const std::string& source) {
        who.CloseWindowFromServer();
        windows.Close(who);
        events.PlayerDeath(who, cause, source);
        who.Put<player::Dead>();
        who.Get<player::Health>().value = 0;
        who.SetSprinting(false);
        digging.Stop(who);
        who.StopUsing();
        who.SendAttributes();
        // A creative client ignores a health of zero and shows the death screen on this event only.
        for (Session* s : players.In(who.DimensionId()))
            s->MobEvent(who.Id(), 3, 0);
        if (!rules.Value("keepinventory"))
            DropEverything(who);
        effects.Clear(who);
        who.StopFalling();
        who.Drop<player::CrossbowHeld>();
        who.Drop<player::OnFire>();
        who.Drop<player::Surroundings>();
        who.Get<player::Air>() = {};
        who.Put<player::LookChanged>();
        const std::string message = who.Name() + " " + Story(cause, Readable(source));
        proto::DeathInfoPacket info;
        info.cause = message;
        who.Send(info);
        if (rules.Value("showdeathmessages"))
            players.Say(message);
        else
            Log("perlite", "{}", message);
    }

    void PlayerDeath::DropEverything(Session& who) {
        std::uniform_real_distribution<double> aside(-0.2, 0.2);
        const auto drop = [&](ItemStack& slot) {
            if (!slot.Empty() && slot.Enchant(enchant::Vanishing) == 0)
                items.Spawn(slot,
                            {who.DimensionId(), who.X(), who.Y() - 1.0, who.Z(), aside(rng), 0.2, aside(rng)},
                            40);
            slot = {};
        };
        auto& inventory = who.Inventory();
        std::ranges::for_each(inventory.main, drop);
        std::ranges::for_each(inventory.armor, drop);
        drop(inventory.offhand);
        drop(inventory.cursor);
        std::ranges::for_each(inventory.craft, drop);
        actors.In(who.DimensionId())
            .Spawn()
            .experience(who.X(), who.Y() - 1.0, who.Z(), std::min(who.XpLevel() * 7, 100));
        who.Get<player::Experience>() = {};
        who.SendInventory();
        players.ShowArmor(who);
    }

    void PlayerDeath::Respawn(Session& who) {
        who.Drop<player::Dead>();
        who.Get<player::Health>() = {.value = who.MaxHealth(), .invulnerable = 60};
        who.Get<player::Food>() = {};
        who.Get<player::Air>() = {};
        who.Drop<player::OnFire>();
        who.StopFalling();
        who.Put<player::LookChanged>();
        who.SendAttributes();
        double x = who.X(), y = who.Y(), z = who.Z();
        // Hardcore has one life: the player stays where they died and watches as a spectator.
        if (!config.hardcore) {
            const auto* bed = who.Find<player::SpawnPoint>();
            x = (bed ? bed->x : spawn.x) + 0.5;
            y = (bed ? bed->y : spawn.y) + Session::kEyeHeight;
            z = (bed ? bed->z : spawn.z) + 0.5;
        }
        who.SendRespawn(x, y, z);
        if (config.hardcore)
            who.SetGameMode(player::GameMode::Spectator);
        else if (who.DimensionId() != kOverworld)
            presence.Move(who, kOverworld, x, y, z);
        else
            who.Teleport(x, y, z);
        events.PlayerRespawn(who);
    }
}
