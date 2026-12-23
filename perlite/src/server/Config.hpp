#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace perlin {
    class ThreadPool;
}

namespace perlin::server {

    struct FlatLayer {
        std::string block;
        int count = 1;
    };

    struct EmbeddedPlugin {
        std::string id, path, manifest;
        uint32_t permissions = 0;
    };

    struct ServerConfig {
        std::string name = "Perlite Server";
        std::string motd = "A Perlite server";
        std::string levelName = "world";
        // The world's folder under worlds/; empty = the level name with characters a path cannot hold
        // replaced. A host that lists several worlds (Perlin's singleplayer) keeps names and folders apart.
        std::string worldFolder;
        // New worlds only: a chest of starting items beside the spawn point, as the game's Bonus Chest does
        bool bonusChest = false;
        bool hardcore = false; // one life: difficulty stays hard and a dead player becomes a spectator
        // Villages, temples and other structures; kept in the world (level.dat) once it exists
        bool generateStructures = true;
        std::string dataDir = ".";
        // An imported behavior pack to generate from, for the comparisons in tests; the server never sets it.
        std::string referencePack;
        bool xboxAuth = false;
        std::vector<std::string> authRootKeys;
        std::string pluginDir;
        bool hostPluginsProvided = false;
        std::vector<EmbeddedPlugin> hostPlugins;
        std::string blockDataDir;
        uint32_t maxPlayers = 20;
        // 0 follows each client; a positive value is the server maximum.
        uint32_t viewDistance = 0;
        uint32_t tickRate = 20;
        int gameMode = 0;
        uint64_t seed = 0;
        std::vector<std::string> operators;
        bool whitelist = false;
        bool lanDiscovery = true;

        bool nethernet = true;
        uint16_t port = 19132;
        std::string bindAddress = "0.0.0.0";
        std::vector<std::string> iceServers;
        bool iceUdpMux = true;
        std::string iceBindAddress;

        std::string generator = "bedrock";
        std::vector<FlatLayer> flatLayers = {
            {"minecraft:bedrock", 1}, {"minecraft:dirt", 2}, {"minecraft:grass_block", 1}};

        bool loopbackOnly = false;

        bool RequiresXboxAuth(bool localConnection) const {
            return xboxAuth && !(loopbackOnly && localConnection);
        }

        bool randomSeed = false;
        std::string levelSeedText;
        int difficulty = 1;
        bool forceGamemode = false;
        bool allowCheats = false;
        uint16_t iceUdpPort = 0;
        bool udpPortsSet = false;
        uint16_t udpPortBegin = 0, udpPortEnd = 0;
        std::string udpPublicAddress;
        uint16_t udpPublicBegin = 0, udpPublicEnd = 0;
        uint32_t tickDistance = 4;
        bool debugLogPackets = false;
        uint32_t idleTimeoutMinutes = 30;
        uint32_t maxThreads = 8;
        // The threads of the program that embeds the server; null for threads of its own.
        ThreadPool* workers = nullptr;
        std::string defaultPermission = "member";
        uint16_t compressionThreshold = 1;
        std::string compressionAlgorithm = "zlib";
        bool blockNetworkIdsAreHashes = true;
        std::string chatRestriction = "None";
        bool packetRateLimiter = true;
        bool texturepackRequired = false;
        bool networkEncryption = true;
        bool encryptLocal = false;
        std::string worldStorage = "leveldb";
        uint32_t autosaveSeconds = 300;
        std::vector<std::pair<std::string, std::string>> extraProperties;

        static ServerConfig LoadDirectory(const std::string& dir, std::string* error = nullptr);
        static ServerConfig LoadProperties(const std::string& path, std::string* error = nullptr);
        bool SaveProperties(const std::string& path) const;
        // The server.properties text for this configuration (what SaveProperties writes).
        std::string PropertiesText() const;
        // The settings a brand-new server starts with; the shipped server.properties is these.
        static ServerConfig FirstRun();
        bool SetProperty(const std::string& key, const std::string& value, std::string* warning = nullptr);
        static uint64_t SeedFromText(const std::string& text);

        static ServerConfig Load(const std::string& path, std::string* error = nullptr);
        bool Save(const std::string& path) const;
    };
}
