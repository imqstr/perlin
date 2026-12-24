#include "network/session/Session.hpp"
#include "network/session/handler/Handlers.hpp"
#include "plugin/ContentRegistry.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/level/WorldClock.hpp"
#include "util/Log.hpp"

#include "perlin/abi.hpp"
#include <perlin/peer_api.hpp>

namespace perlin::server::handler {
    // The client could not read a packet of ours. It names the packet and the reason.
    void reportViolation(const proto::PacketViolationWarningPacket& packet, Session& who) {
        LogWarn("perlite", "{}: client rejected packet {} (type {}, severity {}): {}", who.Label(),
                packet.packetId, static_cast<int>(packet.violationType), static_cast<int>(packet.severity),
                packet.reason);
    }

    void noteDisconnect(const proto::DisconnectPacket& packet, Session& who) {
        Log("perlite", "{} disconnected: reason {}{}", who.Label(), static_cast<int>(packet.reason),
            packet.message.empty() ? std::string() : " \"" + packet.message + "\"");
    }

    void answerTickSync(const proto::TickSyncPacket& packet, Session& who, const WorldClock& clock) {
        proto::TickSyncPacket answer = packet;
        answer.responseTime = static_cast<int64_t>(clock.tick);
        who.Send(answer);
    }

    void answerLatency(const proto::NetworkStackLatencyPacket& packet, Session& who) {
        if (!packet.needsResponse) {
            return;
        }
        proto::NetworkStackLatencyPacket answer = packet;
        answer.needsResponse = 0;
        who.Send(answer);
    }

    void receiveModMessage(const proto::ScriptMessagePacket& packet, Session& who, ContentRegistry& content,
                           PluginEvents& events) {
        constexpr std::string_view kPrefix = "perlin:";
        if (!packet.messageId.starts_with(kPrefix) || packet.messageId.size() > kPrefix.size() + 64 ||
            packet.data.size() > 65536) {
            return;
        }
        const std::string channel = packet.messageId.substr(kPrefix.size());
        if (channel == "perlin:hello") {
            // A client mod for content: it hears of all content from now on.
            who.contentClient = true;
            who.contentClientRevision = ::perlin::peer_api::ParseRevision(packet.data);
            if (who.contentClientRevision >= 8) {
                who.SendModChannel("perlin:api", std::to_string(::perlin::abi::kApiRevision));
            }
            content.Announce();
        } else if (!channel.starts_with(kPrefix)) {
            events.ModChannel(who, channel, packet.data);
        }
    }
}
