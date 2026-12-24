#pragma once
#include "plugin/PluginApi.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "server/player/DamageCause.hpp"

#include <map>
#include <string>
#include <utility>

namespace perlin::server {
    class ActorWorlds;
    class Dimensions;
    class PlayerList;
    class PluginHost;
    class Session;
    struct ItemStack;

    // Tells the plugins what happens. An event that answers bool is true when a plugin stopped it.
    class PluginEvents {
    public:
        PluginEvents(PluginHost& host, const PlayerList& players, Dimensions& dimensions,
                     ActorWorlds& actors);

        void Joined(const Session& who);
        void Left(const Session& who);
        // A plugin can change the message.
        bool Chat(const Session& from, std::string& message);
        void Tick(uint64_t tick);
        bool BlockBreak(const Session& by, const BlockPos& at, const std::string& block);
        bool BlockPlace(const Session& by, const BlockPos& at, const std::string& item);
        void BlockChanged(const BlockChange& change);
        void ChunkGenerated(int dimension, ChunkPos pos);
        void ModChannel(const Session& from, const std::string& channel, const std::string& body);
        void FormShown(const Session& to, uint32_t form, abi::FormKind kind);
        void ContentActors(uint64_t tick);
        bool ItemUse(Session& who, const ItemStack& item, bool offhand, bool onBlock, int x, int y, int z,
                     int face);
        bool PreLogin(Session& who, std::string& reason);
        bool PlayerDamage(Session& who, float& amount, DamageCause cause, Session* attacker,
                          const std::string& source);
        void PlayerDeath(Session& who, DamageCause cause, const std::string& source);
        void PlayerRespawn(Session& who);
        bool PlayerUse(Session& who, int x, int y, int z, int face);
        bool PlayerAttack(Session& who, uint64_t target, float& damage);
        bool EntityDamage(uint64_t id, const char* type, float& amount, Session* attacker);
        void EntityDeath(uint64_t id, const char* type, double x, double y, double z, Session* killer);
        bool EntitySpawn(const std::string& type, uint64_t id, double x, double y, double z, bool natural);
        bool ItemConsume(Session& who, const std::string& item);
        void GameModeChange(Session& who, int from, int to);
        void FormResponse(Session& who, uint32_t form, const std::string& data);
        void PlayerMove(Session& who);
        bool Explosion(double x, double y, double z, float& power, uint64_t source);
        bool ItemDrop(Session& who, const ItemStack& stack);
        bool ItemPickup(Session& who, const ItemStack& stack);
        bool ContainerOpen(Session& who, int x, int y, int z, const std::string& block);
        void DimensionChange(Session& who, int from, int to);
        bool ServerCommand(Session* from, std::string& line);

    private:
        bool Listens(abi::Event event) const;

        PluginHost& host;
        const PlayerList& players;
        Dimensions& dimensions;
        ActorWorlds& actors;
        std::map<std::pair<uint64_t, uint32_t>, abi::FormKind> forms; // player and form -> kind
    };
}
