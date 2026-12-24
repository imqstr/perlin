#pragma once
#include "server/access/Access.hpp"
#include "server/access/BanList.hpp"

#include <string>

namespace perlin::server {
    class PlayerList;
    struct ServerConfig;

    // Who may join and what they may do.
    class AccessControl {
    public:
        AccessControl(const ServerConfig& config, const PlayerList& players);

        void Load();
        // Reads permissions.json again and applies it to the players who are online.
        void ReloadPermissions();
        void ReloadAllowed();

        // "operator", "member" or "visitor".
        std::string PermissionOf(const std::string& name, const std::string& xuid) const;
        bool IsOperator(const std::string& name, const std::string& xuid) const;
        bool IgnoresPlayerLimit(const std::string& name, const std::string& xuid) const;
        // Answers with what changed.
        std::string SetOperator(const std::string& name, bool op);
        std::string PermissionsPath() const;

        AccessList allowed{AccessList::Kind::Allowlist};
        AccessList permissions{AccessList::Kind::Permissions};
        AccessList banned{AccessList::Kind::Allowlist};
        IpBanList bannedAddresses;

    private:
        std::string AllowedPath() const;

        const ServerConfig& config;
        const PlayerList& players;
    };
}
