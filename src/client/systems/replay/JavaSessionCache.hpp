#pragma once
#include "client/systems/replay/ReplayFormat.hpp"
#include "network/java/JavaProtocol.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace perlin::replay {
    // Whether a clientbound Java play packet only changes blocks, so a replay that kept its world can
    // skip it.
    bool IsJavaWorldPacket(java::Version version, uint32_t id);

    // Reduces the packets of a Java connection to the ones that rebuild its current state.
    class JavaSessionCache final : public SessionCache {
    public:
        explicit JavaSessionCache(java::Version version) : version(version) {}

        bool Keeps(Dir dir, uint32_t id) const override;
        void OnPacket(Dir dir, uint32_t id, const std::vector<uint8_t>& body) override;
        void Snapshot(const SnapshotSink& sink) const override;

    private:
        struct Entry {
            uint64_t seq = 0;
            uint32_t id = 0;
            std::vector<uint8_t> body;
        };
        // A packet that sets some parts of an object. A later one replaces it once it sets them all.
        struct Update {
            Entry entry;
            int group = 0;
            std::vector<std::string> parts; // sorted
        };
        using Updates = std::vector<Update>;
        struct Column {
            Entry full;
            std::map<std::string, Entry> changes;
        };
        struct Actor {
            Entry spawn;
            std::string uuid;
            // Offsets of the pose in the spawn packet, which follows the actor. 0: not present.
            size_t position = 0, yaw = 0, pitch = 0, head = 0;
            Updates updates;
        };
        struct ListedPlayer {
            Updates updates;
            bool removed = false; // still needed by the player it spawned
        };
        struct Objective {
            Entry create;
            std::optional<Entry> update;
        };
        using ColumnKey = std::pair<int, int>;

        bool Modern() const {
            return version == java::Version::Release1201;
        }
        static void Put(Updates& updates, Entry entry, int group, std::vector<std::string> parts);
        Updates* ActorUpdates(uint32_t actor);
        void Join(Entry entry, java::Reader& in);
        void Respawn(Entry entry, java::Reader& in);
        void OnWorld(uint32_t shared, Entry entry, java::Reader& in);
        void OnColumnBatch(java::Reader& in);
        void OnExplosion(java::Reader& in);
        void PutBlock(int x, int y, int z, Entry entry);
        void PutChange(ColumnKey column, std::string key, Entry entry);
        void OnSpawn(uint32_t shared, Entry entry, java::Reader& in);
        void OnMove(uint32_t shared, java::Reader& in);
        void OnActorUpdate(uint32_t shared, Entry entry, java::Reader& in);
        void RemoveActor(uint32_t actor);
        void ForgetListed(const std::string& uuid);
        void OnPlayerList(Entry entry, java::Reader& in);
        void OnModernPlayerList(Entry entry, java::Reader& in);
        void OnInterface(uint32_t shared, Entry entry, java::Reader& in);
        void OnMap(Entry entry, java::Reader& in);
        Entry Synthetic(uint32_t id, std::vector<uint8_t> body);
        std::optional<Entry> PositionPacket() const;

        java::Version version;
        uint64_t seq = 0;
        std::optional<Entry> join, respawn, position;
        std::string world; // the dimension the server named last
        uint32_t self = 0;
        Pose pose;
        std::map<std::string, Entry> latest;
        std::map<ColumnKey, Column> columns;
        size_t changes = 0;
        std::unordered_map<uint32_t, Actor> actors;
        Updates selfUpdates;
        std::map<std::string, ListedPlayer> listed;
        std::map<std::string, Updates> teams, bosses;
        std::map<uint32_t, Updates> maps;
        std::map<std::string, Objective> objectives;
        std::map<std::pair<std::string, std::string>, Entry> scores;
        std::map<uint64_t, Entry> localActors;
    };
}
