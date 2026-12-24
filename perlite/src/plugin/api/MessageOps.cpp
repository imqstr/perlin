#include "plugin/api/Ops.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "util/JsonText.hpp"

namespace perlin::server::api {
    using abi::Op;

    namespace {
        std::string Quote(const std::string& text) {
            return "\"" + perlin::json::Escape(text) + "\"";
        }

        std::string FormJson(const abi::Form& f) {
            std::string j;
            if (f.kind == abi::FormKind::Message) {
                const std::string b1 = !f.buttons.empty() ? f.buttons[0].text : "gui.yes";
                const std::string b2 = f.buttons.size() > 1 ? f.buttons[1].text : "gui.no";
                return "{\"type\":\"modal\",\"title\":" + Quote(f.title) + ",\"content\":" + Quote(f.body) +
                       ",\"button1\":" + Quote(b1) + ",\"button2\":" + Quote(b2) + "}";
            }
            if (f.kind == abi::FormKind::Menu) {
                j = "{\"type\":\"form\",\"title\":" + Quote(f.title) + ",\"content\":" + Quote(f.body) +
                    ",\"buttons\":[";
                for (size_t i = 0; i < f.buttons.size(); i++) {
                    const abi::FormButton& b = f.buttons[i];
                    j += (i ? ",{" : "{") + std::string("\"text\":") + Quote(b.text);
                    if (!b.image.empty()) {
                        const bool url = b.image.starts_with("http://") || b.image.starts_with("https://");
                        j += ",\"image\":{\"type\":" + Quote(url ? "url" : "path") +
                             ",\"data\":" + Quote(b.image) + "}";
                    }
                    j += "}";
                }
                return j + "]}";
            }
            j = "{\"type\":\"custom_form\",\"title\":" + Quote(f.title) + ",\"content\":[";
            for (size_t i = 0; i < f.controls.size(); i++) {
                const abi::FormControl& c = f.controls[i];
                std::string e = "{\"text\":" + Quote(c.text);
                const auto options = [&] {
                    std::string o = "[";
                    for (size_t k = 0; k < c.options.size(); k++)
                        o += (k ? "," : "") + Quote(c.options[k]);
                    return o + "]";
                };
                switch (c.kind) {
                case abi::FormElement::Label:
                    e += ",\"type\":\"label\"";
                    break;
                case abi::FormElement::Header:
                    e += ",\"type\":\"header\"";
                    break;
                case abi::FormElement::Divider:
                    e += ",\"type\":\"divider\"";
                    break;
                case abi::FormElement::Toggle:
                    e += ",\"type\":\"toggle\",\"default\":" +
                         std::string(c.defaultText == "true" ? "true" : "false");
                    break;
                case abi::FormElement::Slider:
                    e += ",\"type\":\"slider\",\"min\":" + NumberText(c.min) +
                         ",\"max\":" + NumberText(c.max) + ",\"step\":" + NumberText(c.step) +
                         ",\"default\":" + NumberText(c.defaultNumber);
                    break;
                case abi::FormElement::StepSlider:
                    e += ",\"type\":\"step_slider\",\"steps\":" + options() +
                         ",\"default\":" + std::to_string(static_cast<int>(c.defaultNumber));
                    break;
                case abi::FormElement::Dropdown:
                    e += ",\"type\":\"dropdown\",\"options\":" + options() +
                         ",\"default\":" + std::to_string(static_cast<int>(c.defaultNumber));
                    break;
                case abi::FormElement::Input:
                    e += ",\"type\":\"input\",\"placeholder\":" + Quote(c.placeholder) +
                         ",\"default\":" + Quote(c.defaultText);
                    break;
                }
                j += (i ? "," : "") + e + "}";
            }
            return j + "]}";
        }
    }

    void AddMessageOps(Ops& ops, const PlayerList& players, const Dimensions& dimensions,
                       PluginEvents& events) {
        ops.Handle<Op::Broadcast>([&](PluginCall&, const abi::TextMessage& m) -> Result<void> {
            players.Say(m.text);
            return {};
        });
        ops.Handle<Op::PlayerMessage>([&](PluginCall&, const abi::PlayerText& m) -> Result<void> {
            if (m.player == 0) {
                Log("perlite", "{}", m.text);
                return {};
            }
            Session* s = players.InWorld(m.player);
            if (!s)
                return Fail(Status::NotFound);
            s->SendRaw(m.text);
            return {};
        });
        ops.Handle<Op::PlayerTitle>([&](PluginCall&, const abi::PlayerTitleRequest& r) -> Result<void> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            s->SendTitle(5, "", r.fadeIn, r.stay, r.fadeOut);
            if (!r.subtitle.empty())
                s->SendTitle(3, r.subtitle, r.fadeIn, r.stay, r.fadeOut);
            s->SendTitle(r.title.empty() ? 0 : 2, r.title, r.fadeIn, r.stay, r.fadeOut);
            return {};
        });
        ops.Handle<Op::PlayerActionBar>(
            [&](PluginCall&, const abi::PlayerActionBarRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                s->SendActionBar(r.text);
                return {};
            });
        ops.Handle<Op::PlayerSound>([&](PluginCall&, const abi::PlayerSoundRequest& r) -> Result<void> {
            if (r.sound.empty())
                return Fail(Status::BadArguments);
            if (r.player == 0) {
                for (Session* s : players.InGame())
                    s->PlaySoundTo(r.sound, r.x, r.y, r.z, r.volume, r.pitch);
                return {};
            }
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            s->PlaySoundTo(r.sound, r.x, r.y, r.z, r.volume, r.pitch);
            return {};
        });
        ops.Handle<Op::ParticleAt>([&](PluginCall&, const abi::ParticleAtRequest& r) -> Result<void> {
            if (!dimensions.Valid(static_cast<int>(r.dimension)) || r.name.empty())
                return Fail(Status::BadArguments);
            for (Session* s : players.In(static_cast<int>(r.dimension)))
                s->SpawnParticle(r.name, r.x, r.y, r.z);
            return {};
        });
        ops.Handle<Op::PlayerForm>([&](PluginCall&, const abi::PlayerFormRequest& r) -> Result<uint32_t> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            if (r.form.buttons.size() > 256 || r.form.controls.size() > 256)
                return Fail(Status::BadArguments);
            const uint32_t id = s->ShowForm(FormJson(r.form));
            events.FormShown(*s, id, r.form.kind);
            return id;
        });
        ops.Handle<Op::ModChannelSend>([&](PluginCall&, const abi::ModChannelMessage& m) -> Result<void> {
            if (m.channel.empty() || m.channel.size() > 64 || m.body.size() > 65536 ||
                m.channel.starts_with("perlin:"))
                return Fail(Status::BadArguments);
            const std::string body(m.body.begin(), m.body.end());
            if (m.player == 0) {
                for (Session* s : players.InGame())
                    s->SendModChannel(m.channel, body);
                return {};
            }
            Session* s = players.Find(m.player);
            if (!s)
                return Fail(Status::NotFound);
            s->SendModChannel(m.channel, body);
            return {};
        });
    }
}
