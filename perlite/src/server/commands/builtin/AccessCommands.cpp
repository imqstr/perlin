#include "server/commands/builtin/BuiltinSupport.hpp"
#include "server/access/AccessControl.hpp"

namespace perlin::server {
    void RegisterAccessCommands(CommandRegistry& commands, ServerConfig& config, AccessControl& access,
                                const PlayerList& players) {
        const auto allowlistCommand = [&](CommandCtx& c) {
            const std::string action = str::Lower(c.raw.substr(0, c.raw.find(' ')));
            const auto persist = [&] {
                if (config.loopbackOnly)
                    return;
                std::error_code ec;
                const std::string legacy = config.dataDir + "/server.json";
                if (!std::filesystem::exists(config.dataDir + "/server.properties", ec) &&
                    std::filesystem::exists(legacy, ec))
                    config.Save(legacy);
                else
                    config.SaveProperties(config.dataDir + "/server.properties");
            };
            if (action == "on" || action == "off") {
                config.whitelist = action == "on";
                persist();
                c.Say(std::string("The allowlist is now ") + (config.whitelist ? "turned on" : "turned off"));
            } else if (action == "list") {
                std::string out =
                    "There are " + std::to_string(access.allowed.Entries().size()) + " allowlisted player(s)";
                if (!access.allowed.Entries().empty())
                    out += ": ";
                for (size_t i = 0; i < access.allowed.Entries().size(); i++) {
                    const AccessEntry& e = access.allowed.Entries()[i];
                    out += (i ? ", " : "") + (e.name.empty() ? e.xuid : e.name);
                }
                c.Say(out);
            } else if (action == "reload") {
                access.ReloadAllowed();
                c.Say("Reloaded the allowlist");
            } else if (action == "add") {
                for (const std::string& who : c["targets"].names) {
                    Session* online = players.FindByName(who);
                    const bool added = access.allowed.Add(online ? online->Name() : who,
                                                          online ? online->Xuid() : std::string());
                    c.Say(added ? "Added " + who + " to the allowlist" : "Player is already allowlisted");
                }
            } else if (action == "remove") {
                for (const std::string& who : c["targets"].names) {
                    Session* online = players.FindByName(who);
                    const bool removed =
                        access.allowed.Remove(who) || (online && access.allowed.Remove(online->Xuid()));
                    c.Say(removed ? "Removed " + who + " from the allowlist" : "Player is not allowlisted");
                }
            }
        };
        const std::vector<std::string> allowOverloads = {
            "on", "off", "list", "reload", "add <targets:profiles>", "remove <targets:profiles>"};
        commands.Add({"allowlist", "whitelist"}, "Manage the allowlist", true, allowOverloads,
                     allowlistCommand);
        commands.Add(
            {"permission"}, "List or reload permissions.json", true, {"list", "reload"}, [&](CommandCtx& c) {
                if (c.overload == 0) {
                    std::string out = "Permissions (default " + config.defaultPermission + "), " +
                                      std::to_string(access.permissions.Entries().size()) + " entries:";
                    for (const AccessEntry& e : access.permissions.Entries())
                        out += "\n" + (e.name.empty() ? e.xuid : e.name) + ": " + e.permission;
                    c.Say(out);
                } else {
                    access.ReloadPermissions();
                    c.Say("Reloaded " + access.PermissionsPath());
                }
            });
        commands.Add({"ban"}, "Ban players from the server", true, {"<targets:profiles> [reason:text]"},
                     [&](CommandCtx& c) {
                         const std::string reason =
                             c.Has("reason") ? c["reason"].text : "Banned by an operator";
                         for (const std::string& who : c["targets"].names) {
                             Session* online = players.FindByName(who);
                             const bool added = access.banned.Add(online ? online->Name() : who,
                                                                  online ? online->Xuid() : std::string());
                             if (online)
                                 online->Kick("You are banned from this server: " + reason);
                             c.Say(added ? "Banned " + who + ": " + reason
                                         : "Nothing changed. The player is already banned");
                         }
                     });
        commands.Add({"pardon", "unban"}, "Lift a ban", true, {"<targets:profiles>"}, [&](CommandCtx& c) {
            for (const std::string& who : c["targets"].names)
                c.Say(access.banned.Remove(who) ? "Unbanned " + who
                                                : "Nothing changed. The player isn't banned");
        });
        commands.Add({"banlist"}, "List the banned players", true, {"", "players"}, [&](CommandCtx& c) {
            std::string out = "There are " + std::to_string(access.banned.Entries().size()) + " ban(s)";
            for (const AccessEntry& e : access.banned.Entries())
                out += "\n" + (e.name.empty() ? e.xuid : e.name);
            c.Say(out);
        });
        commands.Add(
            {"ban-ip"}, "Ban an address or the address of a player", true, {"<target:string> [reason:text]"},
            [&](CommandCtx& c) {
                std::string target = c["target"].text;
                std::string ip = target;
                if (!IpBanList::LooksLikeIp(target)) {
                    Session* s = players.FindByName(target);
                    if (!s || s->RemoteAddress().empty()) {
                        c.Fail("Invalid IP address or unknown player");
                        return;
                    }
                    ip = s->RemoteAddress();
                }
                const std::string reason = c.Has("reason") ? c["reason"].text : std::string();
                if (!access.bannedAddresses.Add(ip, reason, c.source ? c.source->Name() : "Server")) {
                    c.Fail("Nothing changed. That IP is already banned");
                    return;
                }
                for (Session* s : players.InGame())
                    if (s->RemoteAddress() == ip)
                        s->Kick(reason.empty() ? "You have been IP banned." : reason);
                c.Say("Banned IP " + ip + (reason.empty() ? std::string() : ": " + reason));
            });
        commands.Add({"pardon-ip", "unban-ip"}, "Remove an address from the ban list", true, {"<ip:string>"},
                     [&](CommandCtx& c) {
                         if (!access.bannedAddresses.Remove(c["ip"].text)) {
                             c.Fail("Nothing changed. That IP isn't banned");
                             return;
                         }
                         c.Say("Unbanned IP " + c["ip"].text);
                     });
        commands.Add({"banlist-ips"}, "List banned addresses", true, {""}, [&](CommandCtx& c) {
            const auto entries = access.bannedAddresses.Entries();
            std::string list;
            for (const IpBan& b : entries)
                list += (list.empty() ? "" : ", ") + b.ip;
            c.Say("There are " + std::to_string(entries.size()) + " banned IPs" +
                  (list.empty() ? std::string() : ": " + list));
        });
    }
}
