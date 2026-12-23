#pragma once

#include "client/systems/model/PacketRecording.hpp"
#include "network/java/1.12.2/Java1122Wire.hpp"
#include "network/java/JavaActorFields.hpp"
#include "network/java/JavaWire.hpp"

namespace perlin {
    class GameSession;
}

namespace perlin::java {
    class PlayPackets {
    public:
        bool Send(uint32_t id, const java::Writer& packet);
        bool Send1122(const java::v1122::Packet& packet);
        bool Handle(uint32_t id, java::Reader& packet);
        // Hands a packet to the replay recorder. Sent packets use the numbers of protocol 47.
        void Record(recording::Source source, uint32_t id, std::span<const uint8_t> body);

        bool DecodeNumbered(uint32_t id, java::Reader& in);
        bool Decode1201(uint32_t id, java::Reader& in);
        bool SendShared(uint32_t id, const java::Writer& packet);
        bool Send1201(uint32_t id, const java::Writer& packet);

    private:
        friend class perlin::GameSession;
        explicit PlayPackets(GameSession& game);
        bool Decode(uint32_t id, java::Reader& packet);
        bool DecodePlayer(uint32_t id, java::Reader& in);
        bool DecodeEntities(uint32_t id, java::Reader& in);
        bool DecodeWorld(uint32_t id, java::Reader& in);
        bool DecodeInterface(uint32_t id, java::Reader& in);
        bool JoinWorld(uint32_t eid, uint8_t mode, int dim, int difficulty, bool flat);
        bool RespawnWorld(uint8_t mode, int dim, int difficulty, bool flat, bool dimensionChanged);
        bool DecodePlayState(uint32_t id, java::Reader& in);
        bool DecodeWorldEvent(uint32_t id, java::Reader& in);
        bool AnnounceChat();
        bool ReadPlayerChat(java::Reader& in);
        bool ReadWorld1201(java::Reader& in, bool respawn);
        bool ReadColumn1201(java::Reader& in, bool full);
        bool ReadBiomes1201(java::Reader& in);
        std::array<uint8_t, 4096> ExpandBiomes1201(const std::array<uint16_t, 64>& samples) const;
        void ApplyBiomes(int x, int z, int y, const std::array<uint16_t, 64>& samples);
        bool Decode1122(uint32_t id, java::Reader& packet);
        bool ReadEntityMetadata(java::Reader& in, uint64_t eid, java::MetadataTarget target,
                                std::vector<java::ActorField>& out);

        GameSession& game;
    };
}
