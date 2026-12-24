#include "network/session/ClientView.hpp"
#include "server/level/WorldClock.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/actor/item/ItemEntity.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/actor/projectile/Fishing.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server {
    namespace {
        uint8_t MobAngle(float degrees) {
            return static_cast<uint8_t>(static_cast<int>(std::floor(degrees / 360.0f * 256.0f)) & 255);
        }

        proto::MetadataDictionaryEntry FloatEntry(proto::MetadataDictionaryEntryKey key, float value) {
            proto::MetadataDictionaryEntry e;
            e.key = key;
            e.type = proto::MetadataDictionaryEntryType::Float;
            e.legacyType = static_cast<uint8_t>(e.type); // DataItem Type byte, = index
            auto& inner = e.value.template emplace<4>();
            inner.template emplace<4>(value);
            return e;
        }

        proto::MetadataDictionaryEntry IntEntry(proto::MetadataDictionaryEntryKey key, int32_t value) {
            proto::MetadataDictionaryEntry e;
            e.key = key;
            e.type = proto::MetadataDictionaryEntryType::Int;
            e.legacyType = static_cast<uint8_t>(e.type); // DataItem Type byte, = index
            auto& inner = e.value.template emplace<4>();
            inner.template emplace<3>(value);
            return e;
        }

        std::vector<proto::MetadataDictionaryEntry> MobMetadata(const Mob& mob) {
            std::vector<proto::MetadataDictionaryEntry> out;
            if (mob.kind == actorkind::FallingBlock)
                out.push_back(IntEntry(proto::MetadataDictionaryEntryKey::Variant,
                                       BlockRegistry::Instance().Hash(mob.block)));
            if (mob.kind == actorkind::PrimedTnt)
                out.push_back(IntEntry(proto::MetadataDictionaryEntryKey::FuseLength, std::max(0, mob.fuse)));
            if (mob.kind == actorkind::ExperienceOrb)
                out.push_back(IntEntry(proto::MetadataDictionaryEntryKey::ExperienceValue, mob.block));
            proto::MetadataDictionaryEntry flags;
            flags.key = proto::MetadataDictionaryEntryKey::Flags;
            flags.type = proto::MetadataDictionaryEntryType::Long;
            flags.legacyType = static_cast<uint8_t>(flags.type); // DataItem Type byte, = index
            flags.value.template emplace<1>(static_cast<int64_t>(ActorManager::Flags(mob)));
            out.push_back(flags);
            const MobBody body = MobRegistry::Instance().BodyOf(mob);
            out.push_back(FloatEntry(proto::MetadataDictionaryEntryKey::Scale, body.scale));
            out.push_back(FloatEntry(proto::MetadataDictionaryEntryKey::BoundingboxWidth, body.width));
            out.push_back(FloatEntry(proto::MetadataDictionaryEntryKey::BoundingboxHeight, body.height));
            if (mob.kind == actorkind::Projectile &&
                (mob.shot == projectile::Arrow || mob.shot == projectile::SplashPotion ||
                 mob.shot == projectile::LingeringPotion))
                out.push_back(IntEntry(proto::MetadataDictionaryEntryKey::PotionAuxValue, mob.pickupMeta));
            if (mob.variant >= 0)
                out.push_back(IntEntry(proto::MetadataDictionaryEntryKey::Variant, mob.variant));
            if (mob.color >= 0) {
                proto::MetadataDictionaryEntry color;
                color.key = proto::MetadataDictionaryEntryKey::Color;
                color.type = proto::MetadataDictionaryEntryType::Byte;
                color.legacyType = static_cast<uint8_t>(color.type);
                color.value.template emplace<4>().template emplace<1>(static_cast<int8_t>(mob.color));
                out.push_back(color);
            }
            if (mob.kind == actorkind::Mob || !mob.customName.empty()) {
                proto::MetadataDictionaryEntry name;
                name.key = proto::MetadataDictionaryEntryKey::Nametag;
                name.type = proto::MetadataDictionaryEntryType::String;
                name.legacyType = static_cast<uint8_t>(name.type);
                name.value.template emplace<4>().template emplace<5>(mob.customName);
                out.push_back(name);
            }
            if (mob.kind == actorkind::Crystal) {
                // Where the crystal's beam points; at its own block when it has none.
                proto::MetadataDictionaryEntry target;
                target.key = proto::MetadataDictionaryEntryKey::BlockTarget;
                target.type = proto::MetadataDictionaryEntryType::Vec3I;
                target.legacyType = static_cast<uint8_t>(target.type);
                auto& inner = target.value.template emplace<4>();
                if (mob.beam)
                    inner.template emplace<7>(proto::Vec3I{mob.beamX, mob.beamY, mob.beamZ});
                else
                    inner.template emplace<7>(proto::Vec3I{static_cast<int32_t>(std::floor(mob.x)),
                                                           static_cast<int32_t>(std::floor(mob.y)),
                                                           static_cast<int32_t>(std::floor(mob.z))});
                out.push_back(target);
            }
            if (mob.kind == actorkind::Mob) {
                // Who the mob is after: the client poses on it (a skeleton draws its bow, a
                // pillager raises its crossbow, a guardian aims its beam). 0 = no target.
                proto::MetadataDictionaryEntry target;
                target.key = proto::MetadataDictionaryEntryKey::TargetEid;
                target.type = proto::MetadataDictionaryEntryType::Long;
                target.legacyType = static_cast<uint8_t>(target.type);
                auto& inner = target.value.template emplace<4>();
                inner.template emplace<8>(static_cast<int64_t>(mob.target));
                out.push_back(target);
            }
            if ((mob.kind == actorkind::Projectile && mob.owner != 0) || !mob.tameOwner.empty()) {
                // Who shot it: the client draws the arrow as theirs and does not hit them with it.
                proto::MetadataDictionaryEntry owner;
                owner.key = proto::MetadataDictionaryEntryKey::OwnerEid;
                owner.type = proto::MetadataDictionaryEntryType::Long;
                owner.legacyType = static_cast<uint8_t>(owner.type);
                auto& inner = owner.value.template emplace<4>();
                inner.template emplace<8>(static_cast<int64_t>(mob.owner));
                out.push_back(owner);
            }
            return out;
        }
    }

    void ClientView::ShowItem(const ItemEntity& item) {
        proto::AddItemEntityPacket p;
        p.entityIdSelf = static_cast<int64_t>(item.id);
        p.runtimeEntityId = item.id;
        p.item = ToWire(item.stack);
        // A world entity does not occupy an inventory stack-network-ID slot.
        p.item.hasStackId = false;
        p.item.stackId.reset();
        p.isFromFishing = item.fromFishing;
        p.position = {static_cast<float>(item.x), static_cast<float>(item.y), static_cast<float>(item.z)};
        p.velocity = {static_cast<float>(item.vx), static_cast<float>(item.vy), static_cast<float>(item.vz)};
        Send(p);
    }

    void ClientView::HideItem(uint64_t id) {
        proto::RemoveEntityPacket p;
        p.entityIdSelf = static_cast<int64_t>(id);
        Send(p);
    }

    void ClientView::MoveItem(const ItemEntity& item) {
        proto::MoveEntityPacket p;
        p.runtimeEntityId = item.id;
        p.flags = item.onGround ? 1 : 0;
        p.position = {static_cast<float>(item.x), static_cast<float>(item.y), static_cast<float>(item.z)};
        Send(p);
    }

    void ClientView::TakeItem(uint64_t itemId, uint64_t takerRuntimeId) {
        proto::TakeItemEntityPacket p;
        p.itemRuntimeId = itemId;
        p.takerRuntimeId = takerRuntimeId;
        Send(p);
    }

    namespace {
        void HookTarget(std::vector<proto::MetadataDictionaryEntry>& meta, const Mob& mob) {
            if (!fishing::IsHook(mob))
                return;
            proto::MetadataDictionaryEntry target;
            target.key = proto::MetadataDictionaryEntryKey::TargetEid;
            target.type = proto::MetadataDictionaryEntryType::Long;
            target.legacyType = static_cast<uint8_t>(target.type);
            target.value.template emplace<4>().template emplace<8>(static_cast<int64_t>(mob.target));
            meta.push_back(std::move(target));
        }
    }
    void ClientView::ShowMob(const Mob& mob) {
        proto::AddEntityPacket p;
        p.uniqueId = static_cast<int64_t>(mob.id);
        p.runtimeId = mob.id;
        p.entityType = mob.def->wireId ? mob.def->wireId : mob.def->id;
        if (mob.def->wireId && contentClient)
            SendModChannel("perlin:entity", std::to_string(mob.id) + " " + mob.def->id);
        p.position = {static_cast<float>(mob.x), static_cast<float>(mob.y), static_cast<float>(mob.z)};
        p.velocity = {static_cast<float>(mob.vx), static_cast<float>(mob.vy), static_cast<float>(mob.vz)};
        p.pitch = mob.pitch;
        p.yaw = mob.yaw;
        p.headYaw = mob.headYaw;
        p.bodyYaw = mob.yaw;
        proto::EntityAttributesEntry hp;
        hp.name = "minecraft:health";
        hp.min = 0;
        hp.value = mob.health;
        hp.max = mob.maxHealth > 0 ? mob.maxHealth : mob.def->health;
        p.attributes.push_back(hp);
        proto::EntityAttributesEntry move;
        move.name = "minecraft:movement";
        move.min = 0;
        move.value = mob.def->speed;
        move.max = 3.4028235e38f;
        p.attributes.push_back(move);
        p.metadata = MobMetadata(mob);
        HookTarget(p.metadata, mob);
        Send(p);
        if (mob.held)
            MobHeldItem(mob);
    }

    ClientView::Encoded ClientView::EncodeMoveMob(const Mob& mob) {
        proto::MoveEntityPacket p;
        p.runtimeEntityId = mob.id;
        p.flags = mob.onGround ? 1 : 0;
        p.position = {static_cast<float>(mob.x), static_cast<float>(mob.y), static_cast<float>(mob.z)};
        p.rotation.pitch = MobAngle(mob.pitch);
        p.rotation.yaw = MobAngle(mob.yaw);
        p.rotation.headYaw = MobAngle(mob.headYaw);
        Encoded e;
        e.id = proto::MoveEntityPacket::kId;
        if (!net::EncodeChecked(p, e.body))
            e.body.clear();
        return e;
    }

    ClientView::Encoded ClientView::EncodeMobMotion(const Mob& mob, uint64_t tick) {
        proto::SetEntityMotionPacket p;
        p.runtimeEntityId = mob.id;
        p.velocity = {static_cast<float>(mob.vx), static_cast<float>(mob.vy), static_cast<float>(mob.vz)};
        p.tick = tick;
        Encoded e;
        e.id = proto::SetEntityMotionPacket::kId;
        if (!net::EncodeChecked(p, e.body))
            e.body.clear();
        return e;
    }

    void ClientView::MoveMob(const Mob& mob) {
        proto::MoveEntityPacket p;
        p.runtimeEntityId = mob.id;
        p.flags = mob.onGround ? 1 : 0;
        p.position = {static_cast<float>(mob.x), static_cast<float>(mob.y), static_cast<float>(mob.z)};
        p.rotation.pitch = MobAngle(mob.pitch);
        p.rotation.yaw = MobAngle(mob.yaw);
        p.rotation.headYaw = MobAngle(mob.headYaw);
        Send(p);
    }

    void ClientView::MobHeldItem(const Mob& mob) {
        proto::MobEquipmentPacket hand;
        hand.runtimeEntityId = mob.id;
        ItemStack stack;
        stack.networkId = mob.held;
        stack.count = mob.held ? 1 : 0;
        hand.item = ToWire(stack);
        hand.item.hasStackId = false;
        hand.item.stackId.reset();
        hand.slot = 0;
        hand.selectedSlot = 0;
        hand.windowId = proto::WindowID::Inventory;
        Send(hand);
    }

    void ClientView::MobData(const Mob& mob) {
        proto::SetEntityDataPacket p;
        p.runtimeEntityId = mob.id;
        p.metadata = MobMetadata(mob);
        HookTarget(p.metadata, mob);
        p.tick = clock.tick;
        Send(p);
        if (mob.kind == actorkind::Mob && !mob.projectile && !mob.tameOwner.empty())
            MobHealth(mob);
    }

    void ClientView::MobHealth(const Mob& mob) {
        proto::UpdateAttributesPacket health;
        health.runtimeEntityId = mob.id;
        health.tick = clock.tick;
        proto::PlayerAttributesEntry hp;
        hp.name = "minecraft:health";
        hp.max = hp.defaultMax = hp.default_ = mob.maxHealth > 0 ? mob.maxHealth : mob.def->health;
        hp.current = std::clamp(mob.health, 0.0f, hp.max);
        health.attributes.push_back(hp);
        Send(health);
    }

    void ClientView::MobMotion(const Mob& mob) {
        proto::SetEntityMotionPacket p;
        p.runtimeEntityId = mob.id;
        p.velocity = {static_cast<float>(mob.vx), static_cast<float>(mob.vy), static_cast<float>(mob.vz)};
        p.tick = clock.tick;
        Send(p);
    }

    void ClientView::CritAnimation(uint64_t id) {
        proto::AnimatePacket p;
        p.actionId = proto::AnimatePacketActionId::CriticalHit;
        p.runtimeEntityId = id;
        Send(p);
    }

    void ClientView::MobEvent(uint64_t id, int event, int data) {
        proto::EntityEventPacket p;
        p.runtimeEntityId = id;
        p.eventId = static_cast<proto::EntityEventPacketEventId>(event);
        p.data = data;
        Send(p);
    }

    void ClientView::BossBar(uint64_t entity, int type, const std::string& title, float progress) {
        proto::BossEventPacket p;
        p.targetEntityId = static_cast<int64_t>(entity);
        p.type = static_cast<proto::BossEventPacketType>(type);
        p.title = title;
        p.filteredTitle = title;
        p.progress = progress;
        p.color = proto::BossEventPacketColor::Purple;
        p.overlay = proto::BossEventPacketOverlay::Progress;
        Send(p);
    }

    void ClientView::ShowCredits() {
        proto::ShowCreditsPacket p;
        p.runtimeEntityId = runtimeId;
        p.status = 0;
        Send(p);
    }

    void ClientView::SendModChannel(const std::string& channel, const std::string& body) {
        proto::ScriptMessagePacket p;
        p.messageId = "perlin:" + channel;
        p.data = body;
        Send(p);
    }
}
