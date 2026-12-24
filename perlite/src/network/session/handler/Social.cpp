#include "network/session/Session.hpp"
#include "network/session/handler/Handlers.hpp"
#include "server/player/PlayerList.hpp"

namespace perlin::server::handler {
    namespace {
        template <class P> void tellOthers(const P& packet, const Session& who, const PlayerList& players) {
            for (Session* other : players.InGame()) {
                if (other != &who) {
                    other->Send(packet);
                }
            }
        }
    }

    void animate(const proto::AnimatePacket& packet, Session& who, const PlayerList& players) {
        proto::AnimatePacket shown = packet;
        shown.runtimeEntityId = who.Id();
        tellOthers(shown, who, players);
    }

    void changeSkin(const proto::PlayerSkinPacket& packet, Session& who, const PlayerList& players) {
        who.SetSkin(packet.skin);
        proto::PlayerSkinPacket shown = packet;
        shown.uuid.bytes = who.UuidBytes();
        tellOthers(shown, who, players);
    }

    void emote(const proto::EmotePacket& packet, Session& who, const PlayerList& players) {
        proto::EmotePacket shown = packet;
        shown.entityId = who.Id();
        shown.xuid = who.Xuid();
        tellOthers(shown, who, players);
    }

    void makeSound(const proto::LevelSoundEventPacket& packet, Session& who, const PlayerList& players) {
        tellOthers(packet, who, players);
    }
}
