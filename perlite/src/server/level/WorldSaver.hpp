#pragma once
#include <chrono>
#include <memory>
#include <string>

namespace perlin::server {
    class ActorWorlds;
    class Containers;
    class Dimensions;
    class DragonFight;
    class GameRules;
    class PlayerList;
    class Portals;
    class Session;
    class Weather;
    class WorldSpawn;
    class WorldStorage;
    struct LevelInfo;
    struct ServerConfig;
    struct WorldClock;

    // The parts of the server whose state a world's files keep.
    struct SavedParts {
        ServerConfig& config;
        WorldClock& clock;
        GameRules& rules;
        Weather& weather;
        WorldSpawn& spawn;
        Dimensions& dimensions;
        const PlayerList& players;
        Containers& containers;
        ActorWorlds& actors;
        Portals& portals;
        DragonFight& fight;
    };

    // Opens the world's folder, and writes the world to it.
    class WorldSaver {
    public:
        explicit WorldSaver(const SavedParts& parts);
        ~WorldSaver();

        // Reads what the world was left with. Without LevelDB or a data folder there is no storage.
        bool Open(std::string& error);
        bool LoadActors(std::string& error);
        void Close();

        // Null for a world that is not kept.
        WorldStorage* Storage() const {
            return storage.get();
        }
        // The world existed before.
        bool Known() const {
            return known;
        }
        // announce: log what is saved, as the stop and save commands do.
        void Save(bool announce = false);
        void SaveLevel();
        // The last chance before the process dies. Runs once.
        void EmergencySave();
        void Autosave();
        void LoadPlayer(Session& who) const;
        void SavePlayer(const Session& who) const;

        bool held = false; // /save hold keeps the autosaves away

    private:
        void Restore(const LevelInfo& info);
        LevelInfo Describe() const;

        SavedParts parts;
        std::unique_ptr<WorldStorage> storage;
        bool known = false;
        std::chrono::steady_clock::time_point lastSave = std::chrono::steady_clock::now();
    };
}
