#include "network/session/Session.hpp"

namespace perlin::server {
    void Session::ShowArmor(const Session& wearer) {
        proto::MobArmorEquipmentPacket p;
        p.runtimeEntityId = wearer.runtimeId;
        p.helmet = ToWire(wearer.inventory.armor[0]);
        p.chestplate = ToWire(wearer.inventory.armor[1]);
        p.leggings = ToWire(wearer.inventory.armor[2]);
        p.boots = ToWire(wearer.inventory.armor[3]);
        Send(p);
    }

    void Session::ShowPlayer(const Session& other) {
        proto::PlayerListPacket list;
        proto::PlayerRecord rec;
        rec.type = proto::PlayerRecordType::Add;
        rec.uuid.bytes = other.uuid;
        rec.entityUniqueId = static_cast<int64_t>(other.runtimeId);
        rec.username = other.name;
        rec.xboxUserId = other.xuid;
        rec.buildPlatform = other.buildPlatform;
        rec.skinData = other.skin;
        rec.playerColor = -1;
        list.records.push_back(std::move(rec));
        Send(list);

        proto::AddPlayerPacket add;
        add.uuid.bytes = other.uuid;
        add.username = other.name;
        add.runtimeId = other.runtimeId;
        add.position = {static_cast<float>(other.posX), static_cast<float>(other.posY),
                        static_cast<float>(other.posZ)};
        add.pitch = other.pitch;
        add.yaw = other.yaw;
        add.headYaw = other.yaw;
        add.gamemode = static_cast<proto::GameMode>(other.GameMode());
        add.uniqueId = static_cast<int64_t>(other.runtimeId);
        add.permissionLevel = other.Operator()  ? proto::PermissionLevel::Operator
                              : other.Visitor() ? proto::PermissionLevel::Visitor
                                                : proto::PermissionLevel::Member;
        add.commandPermission = other.Operator() ? proto::CommandPermissionLevel::Operator
                                                 : proto::CommandPermissionLevel::Normal;
        // The last field is always read by the game: the other player's platform.
        add.deviceOs = static_cast<proto::DeviceOS>(other.buildPlatform);
        Send(add);
    }

    void Session::HidePlayer(const Session& other) {
        proto::RemoveEntityPacket r;
        r.entityIdSelf = static_cast<int64_t>(other.runtimeId);
        Send(r);
        proto::PlayerListPacket list;
        proto::PlayerRecord rec;
        rec.type = proto::PlayerRecordType::Remove;
        rec.legacyType = 1; // the entry's own Action byte: Add = 0, Remove = 1
        rec.uuid.bytes = other.uuid;
        list.records.push_back(std::move(rec));
        Send(list);
    }

    void Session::SendMove(const Session& other, uint8_t mode) {
        proto::MovePlayerPacket m;
        m.runtimeId = other.runtimeId;
        m.position = {static_cast<float>(other.posX), static_cast<float>(other.posY),
                      static_cast<float>(other.posZ)};
        m.pitch = other.pitch;
        m.yaw = other.yaw;
        m.headYaw = other.yaw;
        m.mode = static_cast<proto::MovePlayerPacketMode>(mode);
        Send(m);
    }

    void Session::SetSkin(const proto::Skin& chosen) {
        skin = chosen;
    }
}
