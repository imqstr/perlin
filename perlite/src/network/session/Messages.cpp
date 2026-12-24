#include "network/session/ClientView.hpp"

#include <algorithm>

namespace perlin::server {
    void ClientView::SendTitle(int type, const std::string& text, int fadeIn, int stay, int fadeOut) {
        proto::SetTitlePacket p;
        static const proto::SetTitlePacketType kinds[] = {proto::SetTitlePacketType::Clear,
                                                          proto::SetTitlePacketType::Reset,
                                                          proto::SetTitlePacketType::SetTitle,
                                                          proto::SetTitlePacketType::SetSubtitle,
                                                          proto::SetTitlePacketType::ActionBarMessage,
                                                          proto::SetTitlePacketType::SetDurations};
        p.type = kinds[std::clamp(type, 0, 5)];
        p.text = text;
        p.fadeInTime = fadeIn;
        p.stayTime = stay;
        p.fadeOutTime = fadeOut;
        p.xuid = xuid;
        Send(p);
    }

    // The action bar line, as /title @s actionbar sends it.
    void ClientView::SendActionBar(const std::string& text) {
        SendTitle(4, text, 0, 40, 10);
    }

    void ClientView::SendRaw(const std::string& message) {
        size_t from = 0;
        while (from <= message.size()) {
            const size_t nl = message.find('\n', from);
            const std::string line =
                message.substr(from, nl == std::string::npos ? std::string::npos : nl - from);
            SendText(0, {}, line);
            if (nl == std::string::npos)
                break;
            from = nl + 1;
        }
    }

    void ClientView::SendText(uint8_t type, const std::string& source, const std::string& message) {
        proto::TextPacket t;
        t.needsTranslation = false;
        // The body variant must agree with the message type (MessageOnly / AuthorAndMessage / MessageAndParams).
        switch (static_cast<proto::TextPacketType>(type)) {
        case proto::TextPacketType::Chat:
        case proto::TextPacketType::Whisper:
        case proto::TextPacketType::Announcement:
            t.category = proto::TextPacketCategory::Authored;
            break;
        case proto::TextPacketType::Translation:
        case proto::TextPacketType::Popup:
        case proto::TextPacketType::JukeboxPopup:
            t.category = proto::TextPacketCategory::Parameters;
            break;
        default:
            t.category = proto::TextPacketCategory::MessageOnly;
            break;
        }
        t.type = static_cast<proto::TextPacketType>(type);
        t.sourceName = source;
        t.message = message;
        Send(t);
    }

    void ClientView::Transfer(const std::string& host, uint16_t port) {
        proto::TransferPacket p;
        p.serverAddress = host;
        p.port = port;
        p.reloadWorld = true;
        Send(p);
        Flush();
    }

    uint32_t ClientView::ShowForm(const std::string& json) {
        const uint32_t id = nextFormId++;
        if (openForms.size() > 64)
            openForms.clear();
        openForms.insert(id);
        proto::ModalFormRequestPacket p;
        p.formId = id;
        p.data = json;
        Send(p);
        return id;
    }
}
