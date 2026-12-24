#include "server/commands/builtin/BuiltinSupport.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/level/WorldSpawn.hpp"

namespace perlin::server {
    void RegisterWorldCommands(CommandRegistry& commands, ServerConfig& config, const PlayerList& players,
                               GameRules& rules, WorldClock& clock, Weather& weather, WorldSpawn& spawn) {
        commands.Add({"difficulty"}, "Show or set the difficulty", true,
                     {"", "<difficulty:enum(peaceful|easy|normal|hard)>"}, [&](CommandCtx& c) {
                         if (!c.Has("difficulty")) {
                             c.Say(std::string("The difficulty is ") + DifficultyName(config.difficulty));
                             return;
                         }
                         if (config.hardcore) {
                             c.Fail("The difficulty of a hardcore world is always hard");
                             return;
                         }
                         const std::string d = c["difficulty"].text;
                         config.difficulty = d == "peaceful" ? 0 : d == "easy" ? 1 : d == "normal" ? 2 : 3;
                         for (Session* s : players.InGame())
                             s->SendDifficulty(config.difficulty);
                         c.Say(std::string("The difficulty has been set to ") +
                               DifficultyName(config.difficulty));
                     });
        commands.Add(
            {"changesetting"}, "Change a server setting", true,
            {"allow-cheats <value:enum(true|false)>", "difficulty <value:enum(peaceful|easy|normal|hard)>"},
            [&](CommandCtx& c) {
                if (c.overload == 0) {
                    config.allowCheats = c["value"].text == "true";
                    c.Say("allow-cheats is now " + c["value"].text);
                } else if (config.hardcore) {
                    c.Say("§cThe difficulty of a hardcore world is always hard");
                } else {
                    const std::string d = c["value"].text;
                    config.difficulty = d == "peaceful" ? 0 : d == "easy" ? 1 : d == "normal" ? 2 : 3;
                    for (Session* s : players.InGame())
                        s->SendDifficulty(config.difficulty);
                    c.Say("difficulty is now " + d);
                }
            });
        commands.Add({"time"}, "Change or query the world time", true,
                     {"set <value:enum(day|noon|night|midnight)>", "set <ticks:int>", "add <ticks:int>",
                      "query <what:enum(daytime|gametime|day)>"},
                     [&](CommandCtx& c) {
                         if (c.overload == 0 || c.overload == 1) {
                             int64_t t = 0;
                             if (c.overload == 0) {
                                 const std::string v = c["value"].text;
                                 t = v == "day" ? 1000 : v == "noon" ? 6000 : v == "night" ? 13000 : 18000;
                             } else {
                                 t = c["ticks"].integer;
                             }
                             clock.SetDayTime((clock.dayTime / 24000) * 24000 + ((t % 24000) + 24000) % 24000,
                                              players);
                             c.Say("Set the time to " + std::to_string(t));
                         } else if (c.overload == 2) {
                             clock.SetDayTime(clock.dayTime + c["ticks"].integer, players);
                             c.Say("Set the time to " + std::to_string(clock.dayTime % 24000));
                         } else {
                             const std::string w = c["what"].text;
                             if (w == "daytime")
                                 c.Say("The time is " + std::to_string(clock.dayTime % 24000));
                             else if (w == "gametime")
                                 c.Say("The time is " + std::to_string(clock.tick));
                             else
                                 c.Say("The time is " + std::to_string(clock.dayTime / 24000));
                         }
                     });
        commands.Add(
            {"weather"}, "Set the weather", true, {"<kind:enum(clear|rain|thunder)> [duration:int]"},
            [&](CommandCtx& c) {
                const std::string kind = c["kind"].text;
                if (c.Has("duration") && (c["duration"].integer < 1 || c["duration"].integer > 1000000)) {
                    c.Fail("Integer must not be less than 1, found " + std::to_string(c["duration"].integer));
                    return;
                }
                const int ticks = c.Has("duration") ? static_cast<int>(c["duration"].integer) * 20
                                                    : (kind == "clear" ? 0 : 6000);
                weather.Set(kind == "clear"  ? Weather::Kind::Clear
                            : kind == "rain" ? Weather::Kind::Rain
                                             : Weather::Kind::Thunder,
                            ticks);
                c.Say(kind == "clear"  ? "Changed the weather to clear"
                      : kind == "rain" ? "Changed the weather to rain"
                                       : "Changed the weather to rain and thunder");
            });
        commands.Add({"gamerule"}, "Show or change a game rule", true,
                     {"<rule:string>", "<rule:string> <value:string>"}, [&](CommandCtx& c) {
                         const std::string name = str::Lower(c["rule"].text);
                         const GameRules::Rule* found = rules.Find(name);
                         if (!found) {
                             c.Fail("Incorrect argument for command");
                             c.Fail("/gamerule " + c["rule"].text + "<--[HERE]");
                             return;
                         }
                         const GameRules::Rule& rule = *found;
                         const auto shown = [&](int v) {
                             return rule.boolean ? std::string(v ? "true" : "false") : std::to_string(v);
                         };
                         if (!c.Has("value")) {
                             c.Say("Game rule " + rule.display +
                                   " is currently set to: " + shown(rule.value));
                             return;
                         }
                         const std::string v = str::Lower(c["value"].text);
                         int value = 0;
                         if (rule.boolean) {
                             if (v != "true" && v != "false") {
                                 c.Fail("Invalid boolean, expected 'true' or 'false' but found '" +
                                        c["value"].text + "'");
                                 return;
                             }
                             value = v == "true";
                         } else {
                             char* end = nullptr;
                             const long parsed = std::strtol(v.c_str(), &end, 10);
                             if (v.empty() || *end != '\0') {
                                 c.Fail("Expected integer");
                                 return;
                             }
                             value = static_cast<int>(parsed);
                         }
                         rules.Set(name, value);
                         c.Say("Game rule " + rule.display + " has been updated to " + shown(rule.value));
                     });
        commands.Add({"setworldspawn"}, "Set the world spawn point", true, {"", "<position:blockpos>"},
                     [&](CommandCtx& c) {
                         int x, y, z;
                         if (c.Has("position")) {
                             x = static_cast<int>(c["position"].pos[0]);
                             y = static_cast<int>(c["position"].pos[1]);
                             z = static_cast<int>(c["position"].pos[2]);
                         } else {
                             x = static_cast<int>(std::floor(c.source ? c.source->X() : spawn.x));
                             y = static_cast<int>(std::floor(c.source ? c.source->Y() - 1.62 : spawn.y));
                             z = static_cast<int>(std::floor(c.source ? c.source->Z() : spawn.z));
                         }
                         spawn.Set(x, y, z);
                         c.Say("Set the world spawn point to " + BlockPosText(x, y, z) + " [0.0]");
                     });
        commands.Add({"spawnpoint"}, "Set a player's spawn point", true,
                     {"", "<targets:targets>", "<targets:targets> <position:blockpos>"}, [](CommandCtx& c) {
                         std::vector<Session*> list =
                             c.Has("targets") ? c["targets"].players : std::vector<Session*>{};
                         if (!c.Has("targets")) {
                             if (!c.source) {
                                 c.Fail(
                                     "The console has no spawn point; name a player: /spawnpoint <targets>");
                                 return;
                             }
                             list.push_back(c.source);
                         }
                         for (Session* s : list) {
                             const int x = c.Has("position") ? static_cast<int>(c["position"].pos[0])
                                                             : static_cast<int>(std::floor(s->X()));
                             const int y = c.Has("position") ? static_cast<int>(c["position"].pos[1])
                                                             : static_cast<int>(std::floor(s->Y() - 1.62));
                             const int z = c.Has("position") ? static_cast<int>(c["position"].pos[2])
                                                             : static_cast<int>(std::floor(s->Z()));
                             s->SendSpawnPosition(x, y, z, false);
                             c.Say("Set spawn point to " + BlockPosText(x, y, z) + " for " + s->Name());
                         }
                     });
        commands.Add({"daylock", "alwaysday"}, "Lock the time of day", true, {"", "<lock:enum(true|false)>"},
                     [&](CommandCtx& c) {
                         const bool lock = !c.Has("lock") || c["lock"].text == "true";
                         rules.Set("dodaylightcycle", lock ? 0 : 1);
                         if (lock)
                             clock.SetDayTime(5000, players);
                         c.Say(lock ? "Day-Night cycle locked" : "Day-Night cycle unlocked");
                     });
    }
}
