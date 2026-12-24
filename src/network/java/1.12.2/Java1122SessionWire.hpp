#pragma once

#include "network/java/1.12.2/Java1122Wire.hpp"
#include "network/java/JavaEntityMetadata.hpp"
#include "network/java/JavaInventory.hpp"
#include "network/java/JavaWorldEvents.hpp"

namespace perlin::java::v1122 {
    // Internal semantic IDs of shared session handlers. These are never sent on
    // the wire. New packets retain their protocol-340 ID in a separate range.
    constexpr uint32_t SessionHandler(uint32_t id) {
        constexpr std::array<uint8_t, 80> handlers{
            0x0e, 0x11, 0x2c, 0x0f, 0x10, 0x0c, 0x0b, 0x37, 0x25, 0x35, 0x24, 0x23, 0xff, 0x41, 0x3a, 0x02,
            0x22, 0x32, 0x2e, 0x2d, 0x30, 0x31, 0x2f, 0xff, 0x3f, 0x29, 0x40, 0x1a, 0x27, 0xff, 0x2b, 0xff,
            0xff, 0x28, 0x2a, 0x01, 0x34, 0x14, 0x15, 0x17, 0x16, 0xff, 0x36, 0xff, 0x39, 0x42, 0x38, 0x08,
            0x0a, 0xff, 0x13, 0x1e, 0x48, 0x07, 0x19, 0xff, 0x44, 0x43, 0x09, 0x3d, 0x1c, 0xff, 0x12, 0x04,
            0x1f, 0x06, 0x3b, 0xff, 0x3e, 0x3c, 0x05, 0x03, 0x45, 0xff, 0x47, 0x0d, 0x18, 0xff, 0x20, 0x1d};
        return id < handlers.size() && handlers[id] != 0xff ? handlers[id] : 0x100u + id;
    }

    inline bool ReadEntityPosition(Reader& in, std::array<double, 3>& pos) {
        std::array<double, 3> next{};
        for (double& value : next)
            value = in.F64();
        if (!in.ok || !std::ranges::all_of(next, [](double n) {
                return std::isfinite(n) && std::abs(n) <= 33554432.;
            }))
            return false;
        pos = next;
        return true;
    }
    inline double RelativeCoordinate(Reader& in) {
        return std::bit_cast<int16_t>(in.U16()) / 4096.;
    }

    enum class MetadataType : uint32_t {
        Byte,
        VarInt,
        Float,
        String,
        Chat,
        Slot,
        Boolean,
        Rotation,
        Position,
        OptionalPosition,
        Direction,
        OptionalUuid,
        BlockState,
        Nbt
    };
    struct MetadataValue {
        uint8_t index = 0;
        MetadataType type = MetadataType::Byte;
        int32_t integer = 0;
        float real = 0;
        std::string text;
        Slot item;
        std::array<float, 3> rotation{};
        std::array<int, 3> position{};
        bool present = true;
        Bytes data;
    };
    inline bool ReadMetadata(Reader& in, std::vector<MetadataValue>& out) {
        std::vector<MetadataValue> values;
        std::array<bool, 255> seen{};
        size_t budget = 100000;
        for (;;) {
            const auto index = in.U8();
            if (!in.ok)
                return false;
            if (index == 255) {
                out = std::move(values);
                return true;
            }
            if (seen[index])
                return false;
            seen[index] = true;
            MetadataValue m;
            m.index = index;
            m.type = static_cast<MetadataType>(in.Var());
            switch (m.type) {
            case MetadataType::Byte:
                m.integer = std::bit_cast<int8_t>(in.U8());
                break;
            case MetadataType::VarInt:
            case MetadataType::Direction:
            case MetadataType::BlockState:
                m.integer = std::bit_cast<int32_t>(in.Var());
                break;
            case MetadataType::Float:
                m.real = in.F32();
                break;
            case MetadataType::String:
            case MetadataType::Chat:
                m.text = in.String();
                break;
            case MetadataType::Slot:
                if (!ReadSlot(in, m.item))
                    return false;
                break;
            case MetadataType::Boolean:
                m.integer = in.U8();
                if (m.integer > 1)
                    return false;
                break;
            case MetadataType::Rotation:
                for (auto& value : m.rotation)
                    value = in.F32();
                break;
            case MetadataType::OptionalPosition:
            case MetadataType::OptionalUuid: {
                const auto present = in.U8();
                if (present > 1)
                    return false;
                m.present = present != 0;
                if (!present)
                    break;
                if (m.type == MetadataType::OptionalUuid) {
                    auto uuid = in.Raw(16);
                    m.data.assign(uuid.begin(), uuid.end());
                    break;
                }
                [[fallthrough]];
            }
            case MetadataType::Position:
                in.Position(m.position[0], m.position[1], m.position[2]);
                break;
            case MetadataType::Nbt: {
                const auto start = in.at;
                const auto root = in.U8();
                if (root) {
                    if (root != 10)
                        return false;
                    in.Raw(in.U16());
                    if (!SkipNbtPayload(in, root, 0, budget))
                        return false;
                }
                if (!in.ok)
                    return false;
                const auto bytes = in.data.subspan(start, in.at - start);
                m.data.assign(bytes.begin(), bytes.end());
                break;
            }
            default:
                return false;
            }
            if (!in.ok)
                return false;
            values.push_back(std::move(m));
        }
    }

    // Shared outgoing callers currently use the protocol-47 semantic IDs. Do
    // not forward any raw 47 ID on a 340 connection. Layout changes are encoded
    // here or by a hand-aware caller using a native Packet.
    inline std::optional<Packet> EncodeShared(uint32_t id, std::span<const uint8_t> bytes) {
        Reader in{bytes};
        Packet packet{Serverbound::Ground, {}};
        auto& out = packet.body;
        switch (id) {
        case 0x01:
            packet.id = Serverbound::Chat;
            break;
        case 0x02: {
            packet.id = Serverbound::UseEntity;
            out.Var(in.Var());
            const auto action = in.Var();
            if (action > 2)
                return std::nullopt;
            out.Var(action);
            if (action == 2)
                out.Raw(in.Raw(12));
            if (action != 1)
                out.Var(0);
            break;
        }
        case 0x03:
            packet.id = Serverbound::Ground;
            break;
        case 0x04:
            packet.id = Serverbound::Position;
            break;
        case 0x05:
            packet.id = Serverbound::Look;
            break;
        case 0x06:
            packet.id = Serverbound::PositionLook;
            break;
        case 0x07:
            packet.id = Serverbound::Dig;
            break;
        case 0x09:
            packet.id = Serverbound::HeldItem;
            break;
        case 0x0a:
            packet.id = Serverbound::Animation;
            out.Var(0);
            break;
        case 0x0b:
            packet.id = Serverbound::EntityAction;
            break;
        case 0x0c:
            packet.id = Serverbound::SteerVehicle;
            break;
        case 0x0d:
            packet.id = Serverbound::CloseWindow;
            break;
        case 0x0e:
            packet.id = Serverbound::ClickWindow;
            break;
        case 0x0f:
            packet.id = Serverbound::ConfirmTransaction;
            break;
        case 0x10:
            packet.id = Serverbound::CreativeSlot;
            break;
        case 0x11:
            packet.id = Serverbound::EnchantItem;
            break;
        case 0x13:
            packet.id = Serverbound::Abilities;
            break;
        case 0x15: {
            packet.id = Serverbound::ClientSettings;
            out.String(in.String(64));
            out.U8(in.U8());
            out.Var(in.U8());
            out.U8(in.U8());
            out.U8(in.U8());
            out.Var(1); // right hand, matching the default vanilla setting.
            break;
        }
        case 0x16:
            packet.id = Serverbound::ClientStatus;
            break;
        case 0x17:
            packet.id = Serverbound::PluginMessage;
            break;
        case 0x18:
            packet.id = Serverbound::Spectate;
            break;
        case 0x19:
            packet.id = Serverbound::ResourcePackStatus;
            in.String(160); // 340 no longer includes the resource hash in the reply.
            out.Var(in.Var());
            break;
        default:
            return std::nullopt;
        }
        if (in.at == 0 && out.bytes.empty())
            out.Raw(in.Raw(in.Remaining()));
        if (!Complete(in) || !ValidateServerbound(static_cast<uint32_t>(packet.id), out.bytes))
            return std::nullopt;
        return packet;
    }
}
