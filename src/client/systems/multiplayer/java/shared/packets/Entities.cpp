#include "client/systems/multiplayer/java/GameSession.hpp"
#include "network/java/JavaChunks.hpp"
#include "network/java/1.12.2/Java1122SessionWire.hpp"
#include "network/java/1.12.2/Java1122Registry.hpp"
#include "client/systems/multiplayer/java/shared/JavaSessionInternal.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaLegacyText.hpp"
#include "network/java/JavaEntityMetadata.hpp"
#include "network/java/JavaLegacyBlocks.hpp"
#include "network/java/JavaTarget.hpp"
#include "network/java/JavaWorldEvents.hpp"
#include "network/java/JavaWire.hpp"
#include "util/JsonValue.hpp"
#include "util/Log.hpp"
#include "world/level/block/BlockPalette.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "client/systems/multiplayer/java/shared/PacketSupport.hpp"

namespace perlin {
    using namespace java_session_detail;

    bool java::PlayPackets::DecodeEntities(uint32_t id, java::Reader& in) {
        auto& motion = game.Movement();
        auto& world = game.javaWorld;
        auto& play = game.javaPlay;
        auto& entities = game.Entities();
        auto& uiState = game.ServerUi();
        const auto& rules = game.javaSession->Rules();

        switch (id) {
        case 0x0a: {
            auto eid = in.Var();
            int x, y, z;
            in.Position(x, y, z);
            if (!in.ok || in.Remaining())
                return false;
            world.SetSleeping(eid, true);
            const double bx = x + .5, by = y + .6875, bz = z + .5;
            if (eid == motion.runtimeId) {
                perlin::session::ServerMotion m;
                m.poseChanged = true;
                m.teleport = true;
                m.pos[0] = bx;
                m.pos[1] = by;
                m.pos[2] = bz;
                game.Movement().QueueServerMotion(m);
                play.position = {bx, by, bz};
            } else {
                entity::Entity e;
                if (entities.Find(eid, e))
                    entities.MoveJava(eid, {bx, by, bz}, false, true, std::nullopt, std::nullopt, true);
            }
            return true;
        }
        case 0x0b: {
            auto eid = in.Var();
            auto action = in.U8();
            if (!in.ok)
                return false;
            if (action == 0)
                entities.Swing(eid);
            else if (action == 1) {
                if (eid == motion.runtimeId)
                    game.Player().NoteHurt();
                else
                    entities.Hurt(eid);
            } else if (action == 2) {
                world.SetSleeping(eid, false);
            } else if (rules.animatesCriticalHits && (action == 4 || action == 5)) {
                perlin::session::ParticleEvent event;
                event.javaCriticalTarget = eid;
                event.data = action;
                game.Events().PushParticle(std::move(event));
            }
            return true;
        }
        case 0x0c: {
            auto eid = in.Var();
            auto uuid = java_session_detail::HexUuid(in.Raw(16));
            auto pos = EntityPosition(in, rules);
            float yaw = Angle(in.U8()), pitch = Angle(in.U8());
            auto item = rules.playerSpawnHasItem ? static_cast<int16_t>(in.U16()) : -1;
            std::vector<java::ActorField> meta;
            if (rules.playerSpawnHasMetadata &&
                !ReadEntityMetadata(in, eid, {"minecraft:player", true, true}, meta))
                return false;
            std::string name;
            int mode = -1;
            for (auto& p : uiState.tabPlayers)
                if (p.uuid == uuid) {
                    name = p.name;
                    p.uid = eid;
                    mode = p.javaGameMode;
                    break;
                }
            if (!play.skinRequests.contains(uuid)) {
                java::Textures textures;
                textures.slim = java::DefaultSlim(uuid);
                world.QueueSkin(uuid, textures);
            }
            entities.AddPlayer(eid, eid, uuid, name, pos, pitch, yaw, yaw, 0, java::ItemName(item, 0), true);
            entities.SetJavaPlayerInfo(uuid, name, mode);
            entities.SetBoundingBox(eid, .6f, 1.8f);
            world.ApplyMetadata(eid, meta);
            return true;
        }
        case 0x0d: {
            auto item = in.Var(), collector = in.Var();
            if (rules.legacy->pickupHasCount)
                in.Var();
            if (in.ok)
                entities.Pickup(item, collector);
            return in.ok;
        }
        case 0x0e: {
            auto eid = in.Var();
            const auto& legacy = *rules.legacy;
            in.Raw(legacy.spawnUuidBytes);
            auto kind = in.U8();
            auto pos = EntityPosition(in, rules);
            float pitch = Angle(in.U8()), yaw = Angle(in.U8());
            int32_t data = static_cast<int32_t>(in.U32());
            glm::dvec3 velocity{0};
            const bool moves = legacy.objectAlwaysMoves || data > 0;
            if (moves)
                velocity = EntityVelocity(in);
            if (!in.ok)
                return false;
            const std::string type(legacy.objectType(kind));
            if (!type.empty()) {
                int variant = kind == 10 ? data : 0;
                if (kind == 70) {
                    const uint32_t packed = static_cast<uint32_t>(data);
                    const auto raw = static_cast<uint16_t>(((packed & 0xfff) << 4) | ((packed >> 12) & 15));
                    variant = game.Palette().RuntimeId(world.ResolveBlock(raw));
                }
                entities.AddEntity(eid, eid, type, pos, pitch, yaw, yaw, 0, 1, variant, 0, 0, true);
                if (kind == 1)
                    entities.SetBoundingBox(eid, legacy.boatBox.first, legacy.boatBox.second);
                else if (kind == 10)
                    entities.SetBoundingBox(eid, .98f, .7f);
                else if (kind == 71) {
                    entities.SetBoundingBox(eid, .75f, .75f);
                    entities.SetProperty(eid, "item_frame_direction", static_cast<float>(data));
                } else if (kind == 78)
                    entities.SetBoundingBox(eid, .5f, 1.975f);
                if (moves && kind != 71)
                    entities.SetMotion(eid, velocity);
            }
            return true;
        }
        case 0x0f: {
            auto eid = in.Var();
            const auto& legacy = *rules.legacy;
            in.Raw(legacy.spawnUuidBytes);
            const std::string type(legacy.mobType(legacy.mobId(in)));
            auto pos = EntityPosition(in, rules);
            float yaw = Angle(in.U8()), pitch = Angle(in.U8()), head = Angle(in.U8());
            auto velocity = EntityVelocity(in);
            std::vector<java::ActorField> meta;
            if (!ReadEntityMetadata(in, eid, {type, false, true}, meta))
                return false;
            if (!type.empty()) {
                entities.AddEntity(eid, eid, type, pos, pitch, yaw, head, 0, 1, 0, 0, 0, true);
                if (legacy.mobBox) {
                    if (const auto [width, height] = legacy.mobBox(type, false); width > 0) {
                        entities.SetBoundingBox(eid, width, height);
                    }
                }
                entities.SetMotion(eid, velocity);
                world.ApplyMetadata(eid, meta);
            }
            return true;
        }
        case 0x10: {
            auto eid = in.Var();
            in.Raw(rules.legacy->spawnUuidBytes);
            auto motive = in.String(128);
            int x, y, z;
            in.Position(x, y, z);
            auto direction = in.U8();
            if (in.ok) {
                entities.AddEntity(eid, eid, "minecraft:painting", {x + .5, y + .5, z + .5}, 0,
                                   90.f * direction, 90.f * direction, 0, 1, 0, 0, 0);
                entities.SetPropertyText(eid, "painting_motive", motive);
                entities.SetProperty(eid, "painting_direction", static_cast<float>(direction));
            }
            return in.ok;
        }
        case 0x11: {
            auto eid = in.Var();
            auto pos = EntityPosition(in, rules);
            auto count = in.U16();
            if (in.ok)
                entities.AddEntity(eid, eid, "minecraft:xp_orb", pos, 0, 0, 0, 0, 1, count, 0, 0);
            return in.ok;
        }
        case 0x12: {
            auto eid = in.Var();
            double x = java::WireVelocity(in.U16()), y = java::WireVelocity(in.U16()),
                   z = java::WireVelocity(in.U16());
            if (!in.ok)
                return false;
            if (eid == motion.runtimeId) {
                perlin::session::ServerMotion m;
                m.hasVelocity = true;
                m.javaVelocity = {x, y, z};
                game.Movement().QueueServerMotion(m);
            } else
                entities.SetMotion(eid, {x, y, z});
            return true;
        }
        case 0x13: {
            auto count = in.Var();
            if (count > in.Remaining())
                return false;
            for (uint32_t i = 0; i < count; i++) {
                const auto eid = in.Var();
                if (!in.ok)
                    return false;
                if (static_cast<int64_t>(eid) == motion.ridingUid) {
                    motion.DismountJava();
                }

                if (const auto vehicle = play.passengers.find(eid); vehicle != play.passengers.end()) {
                    for (const auto rider : vehicle->second) {
                        entity::Entity passenger;
                        if (entities.Find(rider, passenger) && passenger.vehicleUid == eid)
                            entities.SetVehicle(rider, 0);
                    }

                    play.passengers.erase(vehicle);
                }

                play.attachedRockets.erase(eid);
                entities.RemoveRuntime(eid);
            }
            return in.ok;
        }
        case 0x14: { // S14 base packet has no coordinates or rotation; do not reset the entity pose.
            in.Var();
            return in.ok && in.Remaining() == 0;
        }
        case 0x15:
        case 0x16:
        case 0x17: {
            auto eid = in.Var();
            double x = 0, y = 0, z = 0;
            float yaw = 0, pitch = 0;
            bool move = id != 0x16, look = id != 0x15;
            if (move) {
                x = rules.relativeMove(in);
                y = rules.relativeMove(in);
                z = rules.relativeMove(in);
            }
            if (look) {
                yaw = Angle(in.U8());
                pitch = Angle(in.U8());
            }
            bool ground = in.U8() != 0;
            if (in.ok)
                entities.MoveJava(eid, {x, y, z}, true, move, look ? std::optional<float>(yaw) : std::nullopt,
                                  look ? std::optional<float>(pitch) : std::nullopt, ground);
            return in.ok;
        }
        case 0x18: {
            auto eid = in.Var();
            const auto pos = EntityPosition(in, rules);
            float yaw = Angle(in.U8()), pitch = Angle(in.U8());
            bool ground = in.U8() != 0;
            if (in.ok)
                entities.MoveJava(eid, pos, false, true, yaw, pitch, ground);
            return in.ok;
        }
        case 0x19: {
            auto eid = in.Var();
            float head = Angle(in.U8());
            if (in.ok)
                entities.RotateJavaHead(eid, head);
            return in.ok;
        }
        case 0x1a: {
            java::EntityStatus event;
            if (!java::ReadEntityStatus(in, event))
                return false;
            const auto eid = event.entity;
            const auto action = event.status;
            if (action == 2 || action == 3) {
                const bool self = eid == motion.runtimeId;
                entity::Entity e;
                const bool known = !self && entities.Find(eid, e);
                // EntityLivingBase.handleStatusUpdate plays the player's sound at
                // the damaged entity, not at the attacker. An attack or arm swing
                // alone does not prove a hit and must never synthesize hurt audio.
                if (self || (known && e.isPlayer)) {
                    static thread_local std::mt19937 rng{std::random_device{}()};
                    std::uniform_real_distribution<float> random(0.f, 1.f);
                    perlin::session::SoundRequest sound;
                    sound.name = java::PlayerStatusSound(action);
                    sound.x = float(self ? play.position[0] : e.pos.x);
                    sound.y = float(self ? play.position[1] : e.pos.y);
                    sound.z = float(self ? play.position[2] : e.pos.z);
                    const float a = random(rng), b = random(rng);
                    sound.pitch = java::LivingDamagePitch(a, b);
                    sound.serverInitiated = true;
                    game.Events().PushSound(std::move(sound));
                }
                if (action == 2) {
                    if (self)
                        game.Player().NoteHurt();
                    else
                        entities.Hurt(eid);
                } else
                    entities.Die(eid);
            } else if (action == 9 && eid == motion.runtimeId) {
                if (rules.finishesUseOnStatus)
                    game.javaInventory.FinishItemUse();
                game.Player().serverStoppedUsingItem = true;
            } else if (action == 35) {
                const bool self = eid == motion.runtimeId;
                entity::Entity e;
                if (!self && !entities.Find(eid, e))
                    return true;
                perlin::session::ParticleEvent particles;
                particles.totemTarget = eid;
                game.Events().PushParticle(std::move(particles));
                perlin::session::SoundRequest sound;
                sound.name = "random.totem";
                sound.x = float(self ? play.position[0] : e.pos.x);
                sound.y = float(self ? play.position[1] : e.pos.y);
                sound.z = float(self ? play.position[2] : e.pos.z);
                sound.serverInitiated = true;
                game.Events().PushSound(std::move(sound));
                if (self)
                    game.World().screenAnimation = {perlin::session::ScreenAnimation::kTotem,
                                                    std::chrono::steady_clock::now()};
            }
            return true;
        }
        case 0x1b: {
            auto eid = static_cast<int32_t>(in.U32()), vehicle = static_cast<int32_t>(in.U32());
            bool leash = in.U8() != 0;
            if (!in.ok)
                return false;
            if (leash)
                return true;
            entity::Entity mount;
            const bool known = vehicle >= 0 && entities.Find(static_cast<uint64_t>(vehicle), mount);
            if (static_cast<uint64_t>(static_cast<uint32_t>(eid)) == motion.runtimeId) {
                const int64_t old = motion.ridingUid;
                if (known) {
                    motion.ridingUid = vehicle;
                    if (!old) {
                        uiState.titleText.SetAction("Press LSHIFT to dismount", TitleTextState::Clock::now());
                    }
                } else if (old) {
                    // Dismounting places the rider on top of the old vehicle.
                    motion.ridingUid = 0;
                    entity::Entity previous;
                    if (entities.FindUnique(old, previous)) {
                        perlin::session::ServerMotion m;
                        m.poseChanged = true;
                        m.teleport = true;
                        m.hasRotation = true;
                        m.javaRelativeAxes = 7;
                        float height = previous.boxHeight;
                        if (height <= 0)
                            height = previous.type == "minecraft:horse"      ? 1.6f
                                     : previous.type == "minecraft:pig"      ? .9f
                                     : previous.type == "minecraft:boat"     ? .6f
                                     : previous.type == "minecraft:minecart" ? .7f
                                                                             : 1.f;
                        m.pos[0] = previous.pos.x;
                        m.pos[1] = previous.pos.y + height;
                        m.pos[2] = previous.pos.z;
                        m.yaw = motion.pose.yaw;
                        m.pitch = motion.pose.pitch;
                        game.Movement().QueueServerMotion(m);
                        play.position = {m.pos[0], m.pos[1], m.pos[2]};
                    }
                }
            }
            entities.SetVehicle(eid, known ? vehicle : 0);
            return true;
        }
        case 0x1c: {
            auto eid = in.Var();
            std::vector<java::ActorField> meta;
            entity::Entity e;
            const bool known = entities.Find(eid, e);
            const bool player = eid == motion.runtimeId || (known && e.isPlayer);
            if (!ReadEntityMetadata(in, eid,
                                    {known ? std::string_view(e.type) : std::string_view{}, player,
                                     player || (known && !e.isItem)},
                                    meta))
                return false;
            world.ApplyMetadata(eid, meta, known ? &e : nullptr);
            return true;
        }
        case 0x1d: {
            auto eid = in.Var();
            auto effect = in.U8();
            const int amp = static_cast<int8_t>(in.U8());
            const auto duration = static_cast<int32_t>(in.Var());
            const auto effectFlags = in.U8();
            const bool particles = (effectFlags & rules.legacy->effectParticleBits) != 0;
            if (!in.ok)
                return false;
            if (eid == motion.runtimeId) {
                const auto now = static_cast<uint64_t>(motion.authTick);
                auto& active = game.Player().activeEffects;
                const auto current = std::ranges::find_if(active, [&](const auto& e) {
                    return e.id == effect;
                });
                // PotionEffect.combine: an effect the player already has only changes to a
                // stronger one, or to a longer one of the same strength.
                if (current != active.end()) {
                    const int left =
                        physics::bds::StatusEffectTicksAt(current->duration, current->appliedTick, now);
                    if (amp > current->amplifier || (amp == current->amplifier && left < duration)) {
                        current->amplifier = amp;
                        current->duration = duration;
                        current->appliedTick = now;
                    }
                    current->particles = particles;
                    return true;
                }
                active.push_back({effect, amp, duration, now, false, particles, true});
            }
            return true;
        }
        case 0x1e: {
            auto eid = in.Var();
            auto effect = in.U8();
            if (in.ok && eid == motion.runtimeId) {
                std::erase_if(game.Player().activeEffects, [&](const auto& e) {
                    return e.id == effect;
                });
            }
            return in.ok;
        }
        case 0x1f: {
            float progress = in.F32();
            auto level = static_cast<int32_t>(in.Var());
            in.Var();
            if (!in.ok)
                return false;
            if (!std::isfinite(progress))
                progress = 0;
            game.Player().vitals.level = level;
            game.Player().vitals.xpProgress = progress;
            return true;
        }
        case 0x20: {
            auto eid = in.Var();
            const bool local = eid == motion.runtimeId;
            auto count = rules.count(in);
            if (!in.ok || count > in.Remaining() / 10)
                return false;
            for (uint32_t i = 0; i < count; i++) {
                const auto name = in.String(rules.attributeNameBytes);
                const auto known =
                    std::ranges::find(rules.attributes, std::string_view(name), &java::AttributeName::name);
                const auto attribute =
                    known == rules.attributes.end() ? std::nullopt : std::optional(known->attribute);
                double base = in.F64();
                auto n = in.Var();
                if (!in.ok || n > in.Remaining() / 25)
                    return false;
                std::array<double, 3> sum{};
                double mult = 1, sprintMult = 1;
                for (uint32_t j = 0; j < n; j++) {
                    auto uuid = java_session_detail::HexUuid(in.Raw(16));
                    double amount = in.F64();
                    auto op = in.U8();
                    if (!in.ok || op > 2)
                        return false; // AttributeModifier rejects other operations.
                    if (local && attribute == java::Attribute::MovementSpeed &&
                        uuid == "662a6b8d-da3e-4c1c-8813-96ea6097278d" && op == 2) {
                        sprintMult = 1 + amount;
                        continue;
                    }
                    if (op == 2)
                        mult *= 1 + amount;
                    else
                        sum[op] += amount;
                }
                double value = java::AttributeValue(base, sum, mult);
                if (!attribute || !std::isfinite(value))
                    continue;

                switch (*attribute) {
                case java::Attribute::MovementSpeed:
                    if (local && std::isfinite(sprintMult)) {
                        play.movementAttribute = {value, sprintMult};
                        game.Player().ownAttributes["minecraft:movement"] =
                            static_cast<float>(std::clamp(value, 0.0, 1024.0));
                    }
                    break;
                case java::Attribute::AttackSpeed:
                    if (local) {
                        play.attackCooldown.speed = std::clamp(value, 0.0, 1024.0);
                    }
                    break;
                case java::Attribute::KnockbackResistance:
                    if (!local)
                        entities.SetJavaKnockbackResistance(eid, value);
                    break;
                case java::Attribute::MaxHealth: {
                    const auto health = static_cast<float>(std::clamp(value, 1.0, 1024.0));
                    if (local) {
                        game.Player().vitals.maxHealth = health;
                    } else
                        entities.SetAttribute(eid, "minecraft:health", 0, health, health);
                    break;
                }
                }
            }
            return in.ok;
        }
        default:
            return false;
        }
    }
}
