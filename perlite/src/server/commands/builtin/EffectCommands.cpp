#include "server/commands/builtin/BuiltinSupport.hpp"
#include "server/level/WorldSpawn.hpp"

namespace perlin::server {
    void RegisterEffectCommands(CommandRegistry& commands, const PlayerList& players,
                                const WorldSpawn& spawn) {
        commands.Add({"transfer"}, "Send players to another server", true,
                     {"<targets:targets> <address:string> [port:int]"}, [](CommandCtx& c) {
                         const uint16_t port =
                             c.Has("port")
                                 ? static_cast<uint16_t>(std::clamp<int64_t>(c["port"].integer, 1, 65535))
                                 : 19132;
                         for (Session* s : c["targets"].players)
                             s->Transfer(c["address"].text, port);
                         c.Say("Transferred " + std::to_string(c["targets"].players.size()) +
                               " player(s) to " + c["address"].text + ":" + std::to_string(port));
                     });
        commands.Add({"playsound"}, "Play a sound", true,
                     {"<sound:string> [targets:targets] [position:pos] [volume:float] [pitch:float]"},
                     [](CommandCtx& c) {
                         std::vector<Session*> targets =
                             c.Has("targets") ? c["targets"].players : std::vector<Session*>{};
                         if (targets.empty() && c.source)
                             targets.push_back(c.source);
                         if (targets.empty()) {
                             c.Fail("No player was found");
                             return;
                         }
                         const float volume = c.Has("volume") ? static_cast<float>(c["volume"].number) : 1.0f;
                         const float pitch = c.Has("pitch") ? static_cast<float>(c["pitch"].number) : 1.0f;
                         for (Session* s : targets) {
                             const double x = c.Has("position") ? c["position"].pos[0] : s->X();
                             const double y = c.Has("position") ? c["position"].pos[1] : s->Y();
                             const double z = c.Has("position") ? c["position"].pos[2] : s->Z();
                             s->PlaySoundTo(c["sound"].text, x, y, z, volume, pitch);
                         }
                         c.Say("Played sound " + c["sound"].text);
                     });
        commands.Add({"stopsound"}, "Stop a sound", true, {"<targets:targets> [sound:string]"},
                     [](CommandCtx& c) {
                         for (Session* s : c["targets"].players)
                             s->StopSound(c.Has("sound") ? c["sound"].text : std::string());
                         c.Say("Stopped sounds");
                     });
        commands.Add({"particle"}, "Create a particle", true, {"<effect:string> [position:pos]"},
                     [&](CommandCtx& c) {
                         const int dim = CommandDimension(c.source);
                         double x = spawn.x, y = spawn.y, z = spawn.z;
                         if (c.source) {
                             x = c.source->X();
                             y = c.source->Y();
                             z = c.source->Z();
                         }
                         if (c.Has("position")) {
                             x = c["position"].pos[0];
                             y = c["position"].pos[1];
                             z = c["position"].pos[2];
                         }
                         for (Session* s : players.In(dim))
                             s->SpawnParticle(c["effect"].text, x, y, z);
                     });
        commands.Add({"damage"}, "Damage players", true, {"<targets:targets> <amount:int>"},
                     [](CommandCtx& c) {
                         const float amount = static_cast<float>(std::max<int64_t>(0, c["amount"].integer));
                         int hit = 0;
                         for (Session* s : c["targets"].players)
                             if (s->Damage(amount, Session::DamageCause::Generic, s->X(), s->Z()))
                                 hit++;
                         c.Say("Applied damage to " + std::to_string(hit) + " player(s)");
                     });
        commands.Add({"tag"}, "Manage the tags on players", true,
                     {"<targets:targets> add <name:string>", "<targets:targets> remove <name:string>",
                      "<targets:targets> list"},
                     [](CommandCtx& c) {
                         const auto& targets = c["targets"].players;
                         if (c.overload == 0) {
                             int added = 0;
                             for (Session* s : targets)
                                 added += s->Tags().insert(c["name"].text).second ? 1 : 0;
                             c.Say("Added tag '" + c["name"].text + "' to " + std::to_string(added) +
                                   " entities");
                         } else if (c.overload == 1) {
                             int removed = 0;
                             for (Session* s : targets)
                                 removed += static_cast<int>(s->Tags().erase(c["name"].text));
                             c.Say("Removed tag '" + c["name"].text + "' from " + std::to_string(removed) +
                                   " entities");
                         } else {
                             for (Session* s : targets) {
                                 std::string list;
                                 for (const std::string& t : s->Tags())
                                     list += (list.empty() ? "" : ", ") + t;
                                 c.Say(s->Name() + " has " + std::to_string(s->Tags().size()) + " tags" +
                                       (list.empty() ? std::string() : ": " + list));
                             }
                         }
                     });
        commands.Add({"testfor"}, "Count the players that match a selector", true, {"<victim:targets>"},
                     [](CommandCtx& c) {
                         const auto& targets = c["victim"].players;
                         if (targets.empty()) {
                             c.Fail("No targets matched selector");
                             return;
                         }
                         std::string names;
                         for (Session* s : targets)
                             names += (names.empty() ? "" : ", ") + s->Name();
                         c.Say("Found " + names);
                     });
    }
}
