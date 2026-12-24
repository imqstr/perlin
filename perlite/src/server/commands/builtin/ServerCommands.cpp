#include "protocol/Version.hpp"
#include "server/commands/builtin/BuiltinSupport.hpp"
#include "server/TickRate.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/WorldClock.hpp"
#include "server/level/WorldSaver.hpp"

namespace perlin::server {
    void RegisterServerCommands(CommandRegistry& commands, ServerConfig& config, TickRate& rate,
                                const WorldClock& clock, const Dimensions& dimensions,
                                const PlayerList& players, const ActorWorlds& actors, WorldSaver& saver,
                                std::function<void()> stop) {
        commands.Add({"stop"}, "Stop the server", true, {""}, [stop](CommandCtx& c) {
            c.Say("Stopping the server");
            stop();
        });
        commands.Add({"save-on"}, "Turn automatic saving on", true, {""}, [](CommandCtx& c) {
            c.Say("Automatic saving is already turned on");
        });
        commands.Add({"save-off"}, "Turn automatic saving off", true, {""}, [](CommandCtx& c) {
            c.Say("Automatic saving is already turned off");
        });
        commands.Add(
            {"about", "version", "ver"}, "Show the server software and version", false, {""},
            [](CommandCtx& c) {
                c.Say(std::string("This server is running Perlite 0.2.0 for Minecraft: Bedrock Edition ") +
                      kBedrockVersion + " (protocol " + std::to_string(kBedrockProtocol) + ")");
            });
        commands.Add({"status", "tps"}, "Show the server's performance", true, {""}, [&](CommandCtx& c) {
            const double tps = rate.PerSecond();
            c.Say("TPS: " + Fixed(tps) + " | players: " + std::to_string(players.InGame().size()) + "/" +
                  std::to_string(config.maxPlayers) + " | chunks: " +
                  std::to_string(dimensions.LoadedChunks()) + " | mobs: " + std::to_string(actors.Count()) +
                  " | uptime: " + std::to_string(clock.tick / 20) + "s");
        });
        commands.Add({"save"}, "Control or check how the server saves the world", true,
                     {"", "<action:enum(hold|resume|query|now)>"}, [&](CommandCtx& c) {
                         const std::string action = c.Has("action") ? c["action"].text : std::string("now");
                         if (!saver.Storage()) {
                             c.Fail("World saving is off (perlite-world-storage=none)");
                             return;
                         }
                         if (action == "hold") {
                             saver.held = true;
                             saver.Save(true);
                             c.Say("Saving... the world is ready to be copied; run /save resume when done");
                         } else if (action == "resume") {
                             saver.held = false;
                             c.Say("Changes to the world are resumed.");
                         } else if (action == "query") {
                             c.Say(saver.held ? "Data saved. Files are now ready to be copied."
                                              : "A previous save has not been held; run /save hold first");
                         } else {
                             saver.Save(true);
                             c.Say("Saved the world");
                         }
                     });
        commands.Add({"save-all"}, "Save the world now", true, {""}, [&](CommandCtx& c) {
            if (!saver.Storage()) {
                c.Fail("World saving is off (perlite-world-storage=none)");
                return;
            }
            saver.Save(true);
            c.Say("Saved the world");
        });
        commands.Add({"setmaxplayers"}, "Set the most players that can join", true, {"<maxPlayers:int>"},
                     [&](CommandCtx& c) {
                         const int n =
                             static_cast<int>(std::clamp<int64_t>(c["maxPlayers"].integer, 1, 1000));
                         config.maxPlayers = n;
                         c.Say("Set max players to " + std::to_string(n));
                     });
        commands.Add({"tick"}, "Query or control the game's tick rate", true,
                     {"query", "rate <rate:float>", "freeze", "unfreeze", "step", "step <time:string>",
                      "sprint stop", "sprint <time:string>"},
                     [&](CommandCtx& c) {
                         c.Say(rate.Command(c.raw));
                     });
    }
}
