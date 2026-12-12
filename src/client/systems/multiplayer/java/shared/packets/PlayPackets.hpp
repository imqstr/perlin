#pragma once

#include "network/java/1.12.2/Java1122Wire.hpp"
#include "network/java/JavaEntityMetadata.hpp"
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

    private:
        friend class perlin::GameSession;
        explicit PlayPackets(GameSession& game);
        bool Decode(uint32_t id, java::Reader& packet);
        bool DecodePlayer(uint32_t id, java::Reader& in);
        bool DecodeEntities(uint32_t id, java::Reader& in);
        bool DecodeWorld(uint32_t id, java::Reader& in);
        bool DecodeInterface(uint32_t id, java::Reader& in);
        bool Decode1122(uint32_t id, java::Reader& packet);
        bool ReadEntityMetadata(java::Reader& in, uint64_t eid, std::string_view type, bool player,
                                bool living, std::vector<java::Metadata>& out);

        GameSession& game;
    };
}
