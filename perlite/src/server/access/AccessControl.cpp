#include "server/access/AccessControl.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/Config.hpp"
#include "server/player/PlayerList.hpp"

#include <filesystem>

namespace perlin::server {
    AccessControl::AccessControl(const ServerConfig& config, const PlayerList& players)
        : config(config), players(players) {}

    std::string AccessControl::AllowedPath() const {
        const std::string legacy = config.dataDir + "/whitelist.json";
        std::error_code ec;
        return std::filesystem::exists(legacy, ec) ? legacy : config.dataDir + "/allowlist.json";
    }

    std::string AccessControl::PermissionsPath() const {
        return config.dataDir + "/permissions.json";
    }

    void AccessControl::Load() {
        const bool persist = !config.loopbackOnly;
        const auto file = [&](const std::string& path) {
            return persist ? path : std::string();
        };
        allowed.Load(file(AllowedPath()));
        banned.Load(file(config.dataDir + "/banned-players.json"));
        bannedAddresses.Load(file(config.dataDir + "/banned-ips.json"));
        const bool fresh = persist && !std::filesystem::exists(PermissionsPath());
        permissions.Load(file(PermissionsPath()));
        if (fresh) {
            AccessList legacyOps;
            legacyOps.Load(config.dataDir + "/ops.json");
            for (const AccessEntry& e : legacyOps.Entries())
                permissions.SetPermission(e.name, e.xuid, "operator");
            if (!legacyOps.Entries().empty())
                Log("perlite", "Imported {} operators from ops.json into permissions.json",
                    legacyOps.Entries().size());
        }
        for (const std::string& name : config.operators)
            permissions.SetPermission(name, std::string(), "operator");
        if (persist) {
            permissions.Save();
            allowed.Save();
        }
        if (config.whitelist && persist)
            Log("perlite", "Allow-list is on: {} entries in {}", allowed.Entries().size(), allowed.Path());
    }

    void AccessControl::ReloadPermissions() {
        permissions.Load(PermissionsPath());
        for (Session* s : players.InGame())
            s->SetOperator(IsOperator(s->Name(), s->Xuid()));
    }

    void AccessControl::ReloadAllowed() {
        allowed.Load(AllowedPath());
    }

    std::string AccessControl::PermissionOf(const std::string& name, const std::string& xuid) const {
        if (const AccessEntry* e = permissions.Find(name, xuid))
            if (e->permission == "operator" || e->permission == "member" || e->permission == "visitor")
                return e->permission;
        return config.defaultPermission;
    }

    bool AccessControl::IsOperator(const std::string& name, const std::string& xuid) const {
        return config.loopbackOnly || PermissionOf(name, xuid) == "operator";
    }

    bool AccessControl::IgnoresPlayerLimit(const std::string& name, const std::string& xuid) const {
        const AccessEntry* e = allowed.Find(name, xuid);
        return e && e->ignoresPlayerLimit;
    }

    std::string AccessControl::SetOperator(const std::string& name, bool op) {
        Session* online = players.FindByName(name);
        const std::string shown = online ? online->Name() : name;
        const std::string xuid = online ? online->Xuid() : std::string();
        const bool already = PermissionOf(shown, xuid) == "operator";
        permissions.SetPermission(shown, xuid, op ? "operator" : "member");
        if (online)
            online->SetOperator(op);
        if (op)
            return already ? shown + " is already an operator" : "Opped " + shown;
        return already ? "De-opped " + shown : shown + " is not an operator";
    }
}
