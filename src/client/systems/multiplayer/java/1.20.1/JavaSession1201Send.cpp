#include "client/systems/multiplayer/java/GameSession.hpp"

#include "client/systems/multiplayer/java/1.20.1/Session.hpp"

#include <algorithm>
#include <chrono>
#include "network/http/Http.hpp"
#include <openssl/crypto.h>
#include <openssl/rand.h>

namespace perlin {
    void java::PlayerActions::PrepareChat(const std::string& token) {
        auto response = http::Request("api.minecraftservices.com", 443, true, "POST", "/player/certificates",
                                      {}, "application/json", {{"Authorization", "Bearer " + token}});

        if (response.status == 200)
            game.javaPlay.chatSigner.Load(game.javaPlay.profileId, response.body);

        OPENSSL_cleanse(response.body.data(), response.body.size());
    }

    bool java::PlayerActions::Use1201(const std::optional<java::session::BlockHit>& hit, bool offhand) {
        const auto packet = java::session::v1201::EncodeUse(*hit, offhand, game.javaPlay.sequence + 1);
        if (!game.javaSession->SendNative(packet))
            return false;

        ++game.javaPlay.sequence;
        return true;
    }

    bool java::PlayerActions::UseInAir1201(bool offhand, std::optional<java::PositionLook> view) {
        const auto pose = view.value_or(java::PositionLook{game.javaPlay.position, game.motionState.pose.yaw,
                                                           game.motionState.pose.pitch});
        if (!java::ValidPositionLook(pose))
            return false;

        // This extra position packet does not advance the walking report timer.
        java::Writer position;
        java::v763::WritePlayerPose(position, pose, game.motionState.pose.onGround);
        if (!game.javaPlay.Transport()->Send(0x15, position.bytes))
            return false;

        java::Writer use;
        java::v763::WriteUseItem(use, offhand, game.javaPlay.sequence + 1);
        if (!game.javaPlay.Transport()->Send(0x32, use.bytes))
            return false;

        ++game.javaPlay.sequence;
        return true;
    }

    bool java::PlayerActions::Ride1201(const movement::MoveInput& input) {
        auto* transport = game.javaPlay.Transport();
        const auto* vehicle = SteeredVehicle(input);
        entity::Entity current;
        const bool sendBoat = vehicle && game.entities.Find(vehicle->runtime, current) &&
                              current.spawnSerial == vehicle->spawnSerial &&
                              current.javaVehicleCorrectionSerial == vehicle->correctionSerial;
        if (!sendBoat)
            return SendRiderInput(input);

        const java::PositionLook pose{vehicle->position, vehicle->yaw, vehicle->pitch};
        java::Writer paddles;
        java::v763::WritePaddles(paddles, vehicle->paddles);
        java::Writer position;
        java::v763::WriteVehicle(position, pose);
        if (!java::ValidPositionLook(pose) || !transport->Send(0x19, paddles.bytes) ||
            !SendRiderInput(input) || !transport->Send(0x18, position.bytes))
            return false;

        // After the vehicle move a controlling passenger also reports its sprinting.
        const bool sprinting =
            std::ranges::contains(input.flags, 20u) || std::ranges::contains(input.flags, 25u);
        if (sprinting != game.javaPlay.sentSprint) {
            if (!SendCommand(sprinting ? 3 : 4))
                return false;
            game.javaPlay.sentSprint = sprinting;
        }
        return true;
    }

    bool java::InventoryActions::SendPredictedClick(const ClickRequest& click) {
        auto& play = game.javaPlay;
        auto predicted = play.inventory;
        if (click.mode == 2 && click.button == 40) {
            if (!predicted.SwapOffhand(click.slot))
                return false;
        } else {
            predicted.Click(click.slot, click.button, click.mode, game.playerState.instabuild);
        }

        predicted.RefreshWorkstation(play.inventory);
        if (predicted.kind == java::WindowKind::Smithing && predicted.container.size() == 4 &&
            predicted.container != play.inventory.container) {
            const auto inputs = std::span<const java::Slot>(predicted.container).first(3);
            std::span<const uint32_t> trimmable;
            const auto items = play.state1201.tags.find("minecraft:item");
            if (items != play.state1201.tags.end()) {
                const auto armor = items->second.find("minecraft:trimmable_armor");
                if (armor != items->second.end())
                    trimmable = armor->second;
            }

            predicted.container[3] = play.state1201.book.SmithingResult(inputs, play.trims, trimmable);
        }

        java::Writer packet;
        packet.U8(play.inventory.window);
        packet.Var(play.inventory.window ? play.menuState : play.playerState);
        packet.U16(click.slot);
        packet.U8(click.button);
        packet.Var(click.mode);

        std::vector<int> changes;
        for (int i = 0; i < predicted.Size(); ++i) {
            if (*predicted.At(i) != *play.inventory.At(i))
                changes.push_back(i);
        }

        packet.Var(changes.size());
        for (int index : changes) {
            packet.U16(index);
            if (!java::v763::WriteItem(packet, *predicted.At(index)))
                return false;
        }

        if (!java::v763::WriteItem(packet, predicted.cursor))
            return false;

        if (!play.Transport()->Send(0x0b, packet.bytes))
            return false;

        play.inventory = std::move(predicted);
        if (click.slot >= 0 && click.slot <= (play.inventory.window ? 9 : 4))
            play.state1201.book.ghost.clear();
        return true;
    }

    bool java::PlayPackets::Send1201(uint32_t id, const java::Writer& packet) {
        java::Reader in{packet.bytes};
        java::Writer out;

        switch (id) {
        case 0x01: {
            auto text = in.String();
            if (!in.ok || text.empty() || in.Remaining())
                return false;

            const bool command = text.starts_with('/');
            if (game.javaPlay.secureChat && !game.javaPlay.chatSigner.Active() && !command)
                return false;

            java::v763::ChatMessage message;
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            message.timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
            message.text = command ? text.substr(1) : text;
            message.seen = game.javaPlay.chatHistory.Seen();

            if (RAND_bytes(reinterpret_cast<unsigned char*>(&message.salt), sizeof(message.salt)) != 1)
                return false;

            out.String(message.text);
            out.U64(message.timestamp);
            out.U64(message.salt);

            auto signer = game.javaPlay.chatSigner;
            java::Bytes signature;
            if (command) {
                const auto [name, argument] = game.javaPlay.state1201.commands.SignedArgument(message.text);
                if (game.javaPlay.chatSigner.Active() && !name.empty()) {
                    message.text = argument;
                    if (!signer.Sign(message, signature))
                        return false;

                    out.Var(1);
                    out.String(name);
                    out.Raw(signature);
                } else {
                    out.Var(0);
                }
            } else {
                if (game.javaPlay.chatSigner.Active() && !signer.Sign(message, signature))
                    return false;

                out.U8(!signature.empty());
                out.Raw(signature);
            }

            game.javaPlay.chatHistory.WriteUpdate(out);
            if (!game.javaPlay.Transport()->Send(command ? 0x04 : 0x05, out.bytes))
                return false;

            game.javaPlay.chatSigner = std::move(signer);
            game.javaPlay.chatHistory.CommitUpdate();
            return true;
        }

        case 0x02: {
            in.Var();
            const auto action = in.Var();
            if (!in.ok || action > 2)
                return false;

            out.Raw(packet.bytes);
            out.U8(game.javaPlay.sentSneak);
            return game.javaPlay.Transport()->Send(0x10, out.bytes);
        }

        case 0x07: {
            const auto action = in.U8();
            int x, y, z;
            in.Position(x, y, z);
            const auto face = in.U8();

            if (!in.ok || in.Remaining())
                return false;

            const auto sequence = action <= 2 ? ++game.javaPlay.sequence : 0;
            java::v763::WriteAction(out, action, x, y, z, face, sequence);
            return game.javaPlay.Transport()->Send(0x1d, out.bytes);
        }

        case 0x0a:
            return game.javaPlay.Transport()->Send(0x2f, packet.bytes);

        case 0x10: {
            out.U16(in.U16());
            java::Slot item;
            if (!java::ReadSlot(in, item) || !java::v763::WriteItem(out, item))
                return false;

            return game.javaPlay.Transport()->Send(0x2b, out.bytes);
        }

        case 0x13:
            out.U8(in.U8() & 2);
            return in.ok && game.javaPlay.Transport()->Send(0x1c, out.bytes);

        case 0x16:
            if (in.Var() > 1 || !in.ok)
                return false;

            return game.javaPlay.Transport()->Send(0x07, packet.bytes);

        case 0x17: {
            const auto channel = in.String();
            if (!in.ok)
                return false;

            if (channel == "MC|ItemName")
                return game.javaPlay.Transport()->Send(0x23, in.Raw(in.Remaining()));

            if (channel == "MC|TrSel") {
                out.Var(in.U32());
                return in.ok && !in.Remaining() && game.javaPlay.Transport()->Send(0x26, out.bytes);
            }

            if (channel == "MC|Beacon") {
                for (int i = 0; i < 2; ++i) {
                    const auto effect = int32_t(in.U32());
                    out.U8(effect > 0);
                    if (effect > 0)
                        out.Var(effect);
                }

                return in.ok && !in.Remaining() && game.javaPlay.Transport()->Send(0x27, out.bytes);
            }

            return channel.contains(':') && game.javaPlay.Transport()->Send(0x0d, packet.bytes);
        }

        default:
            return game.javaSession->SendShared(id, packet);
        }
    }
}
