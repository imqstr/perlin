#include "network/session/Session.hpp"
#include "network/session/handler/Handlers.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/commands/CommandRegistry.hpp"
#include "server/player/PlayerList.hpp"
#include "util/Log.hpp"
#include "util/Strings.hpp"

namespace perlin::server::handler {
    namespace {
        void run(const std::string& line, Session& who, CommandRegistry& commands) {
            const std::string trimmed = str::Trim(line);
            Log("perlite", "{} issued server command: {}{}", who.Name(), trimmed.starts_with("/") ? "" : "/",
                trimmed);
            commands.Run(&who, line);
        }
    }

    void chat(const proto::TextPacket& packet, Session& who, const PlayerList& players,
              CommandRegistry& commands, PluginEvents& events) {
        if (packet.type != proto::TextPacketType::Chat || packet.message.empty()) {
            return;
        }
        std::string message = packet.message.substr(0, 512);
        who.NoteActive();
        if (message.starts_with('/')) {
            run(message, who, commands);
            return;
        }
        if (events.Chat(who, message)) {
            return;
        }
        Log("perlite", "<{}> {}", who.Name(), message);
        for (Session* reader : players.InGame()) {
            reader->SendText(1, who.Name(), message);
        }
    }

    void runCommand(const proto::CommandRequestPacket& packet, Session& who, CommandRegistry& commands) {
        who.NoteActive();
        run(packet.command, who, commands);
    }

    void answerForm(const proto::ModalFormResponsePacket& packet, Session& who, PluginEvents& events) {
        if (who.TakeForm(packet.formId)) {
            events.FormResponse(who, packet.formId, packet.data.value_or(std::string()));
        }
    }
}
