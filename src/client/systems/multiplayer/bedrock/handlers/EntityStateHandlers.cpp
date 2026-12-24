#include "client/systems/multiplayer/bedrock/handlers/Handlers.hpp"
#include "util/Log.hpp"
#include "client/systems/multiplayer/bedrock/Emote.hpp"
#include "client/systems/multiplayer/bedrock/handlers/HandlerSupport.hpp"
#include "client/systems/actor/Molang.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"
#include "util/Strings.hpp"

#include <cmath>

namespace perlin {
    using namespace proto;
    using namespace handlers;

    namespace {
        constexpr int kAnimateHandProtocol = 2225;

        bool SameAppearance(const entity::SkinData& a, const entity::SkinData& b) {
            return a.skinWidth == b.skinWidth && a.capeWidth == b.capeWidth && a.slim == b.slim &&
                   a.persona == b.persona && !a.face && !b.face && a.geometryName == b.geometryName &&
                   a.geometryJson == b.geometryJson && a.skinRgba == b.skinRgba && a.capeRgba == b.capeRgba;
        }

        // The game keeps the player's own skin unless the server marks the
        // one it sends as overriding. A skin without a usable image also gives the player's own back.
        void WearServerSkin(session::ServerUiState& ui, bool overriding,
                            const std::shared_ptr<const entity::SkinData>& skin) {
            if (!overriding || skin->skinRgba.empty())
                ui.ownSkin.reset();
            else if (!ui.ownSkin || !SameAppearance(*ui.ownSkin, *skin))
                ui.ownSkin = skin;
        }
    }

    void bedrock::Handlers::BindEntityState(GameSession& game) {
        game.On<PlayerListPacket>([&game](const PlayerListPacket& p) {
            auto& uiState = game.ServerUi();

            for (const PlayerRecord& r : p.records) {
                const std::string key = UuidKey(r.uuid);
                if (r.type == PlayerRecordType::Add) {
                    auto skin = ConvertSkin(r.skinData);
                    game.Entities().SetSkin(key, skin);
                    if (r.entityUniqueId != 0 && r.entityUniqueId == game.Movement().SelfUid())
                        WearServerSkin(uiState, r.skinData.overridingPlayerAppearance, skin);
                    bool found = false;
                    for (session::TabPlayer& t : uiState.tabPlayers)
                        if (t.uuid == key) {
                            t.name = r.username;
                            t.skin = skin;
                            found = true;
                        }
                    if (!found) {
                        session::TabPlayer tp{key, r.username, skin};
                        tp.uid = r.entityUniqueId;
                        uiState.tabPlayers.push_back(std::move(tp));
                    }
                    for (session::TabPlayer& t : uiState.tabPlayers)
                        if (t.uuid == key) {
                            t.uid = r.entityUniqueId;
                            if (const auto pm = uiState.permByUid.find(t.uid); pm != uiState.permByUid.end())
                                t.perm = pm->second;
                        }
                } else {
                    game.Entities().RemoveSkin(key);
                    uiState.tabPlayers.erase(std::remove_if(uiState.tabPlayers.begin(),
                                                            uiState.tabPlayers.end(),
                                                            [&](const session::TabPlayer& t) {
                                                                return t.uuid == key;
                                                            }),
                                             uiState.tabPlayers.end());
                }
            }
        });

        game.On<PlayerSkinPacket>([&game](const PlayerSkinPacket& p) {
            const std::string key = UuidKey(p.uuid);
            auto skin = ConvertSkin(p.skin);
            game.Entities().SetSkin(key, skin, false);
            for (session::TabPlayer& t : game.ServerUi().tabPlayers)
                if (t.uuid == key) {
                    t.skin = skin;
                    if (t.uid != 0 && t.uid == game.Movement().SelfUid())
                        WearServerSkin(game.ServerUi(), p.skin.overridingPlayerAppearance, skin);
                }
        });

        game.On<MobEquipmentPacket>([&game](const MobEquipmentPacket& p) {
            if (game.Movement().runtimeId != 0 && p.runtimeEntityId == game.Movement().runtimeId)
                return;
            std::string name;
            if (const auto it = game.inventoryState.itemNames.find(p.item.networkId);
                p.item.networkId != 0 && it != game.inventoryState.itemNames.end())
                name = it->second;
            const CrossbowState crossbow = name == "minecraft:crossbow"
                                               ? game.inventoryState.ConvertItemStack(p.item).crossbow
                                               : CrossbowState{};
            if (static_cast<int>(p.windowId) == 119)
                game.Entities().SetOffHand(p.runtimeEntityId, name, static_cast<int>(p.item.metadata), {},
                                           crossbow);
            else
                game.Entities().SetHeld(p.runtimeEntityId, name, static_cast<int>(p.item.metadata), {},
                                        crossbow);
        });

        game.On<MobArmorEquipmentPacket>([&game](const MobArmorEquipmentPacket& p) {
            if (game.Movement().runtimeId != 0 && p.runtimeEntityId == game.Movement().runtimeId)
                return;
            const ItemV4* items[] = {&p.helmet, &p.chestplate, &p.leggings, &p.boots};
            for (int slot = 0; slot < 4; ++slot) {
                const auto item = game.inventoryState.ConvertItemStack(*items[slot]);
                const int64_t color = item.hasColor ? static_cast<int64_t>(item.color & 0xFFFFFFu) : -1;
                game.Entities().SetArmor(p.runtimeEntityId, slot, item.name, color, item.enchanted);
            }
        });

        game.On<AnimateEntityPacket>([&game](const AnimateEntityPacket& p) {
            constexpr size_t maxIdentifier = 256;
            constexpr size_t maxExpression = 1024;
            if (p.animation.empty() || p.animation.size() > maxIdentifier ||
                p.nextState.size() > maxIdentifier || p.controller.size() > maxIdentifier ||
                p.stopCondition.size() > maxExpression || !std::isfinite(p.blendOutTime) ||
                p.runtimeEntityIds.empty())
                return;

            // Participating servers can send an animation event for viewers
            // using the companion resource pack. Prefer the local clip on Perlin.
            // Playback::Start ignores duplicates from a parallel emote relay.
            if (const auto* clip = emotes::FindAnimation(p.animation, p.controller)) {
                const auto self = game.Movement().runtimeId;
                if (self)
                    for (const auto id : p.runtimeEntityIds)
                        if (id && id != self)
                            game.Entities().StartRemoteEmote(id, clip->id);
                return;
            }
            auto animation = std::make_shared<entity::ServerAnimation>();
            animation->animation = p.animation;
            animation->controller = p.controller;
            animation->nextState = p.nextState;
            animation->blendOutTime = std::max(p.blendOutTime, 0.0f);
            if (!p.stopCondition.empty()) {
                auto expression = molang::Expr::Parse(p.stopCondition);
                if (!expression->Ok())
                    return;
                animation->stop = std::move(expression);
            }
            game.Entities().PlayServerAnimation(p.runtimeEntityIds, game.Movement().runtimeId, animation);
        });

        game.On<EmotePacket>([&game](const EmotePacket& p) {
            const auto id = bedrock::RemoteEmote(p, game.Movement().runtimeId);
            if (id != emotes::Id::None)
                game.Entities().StartRemoteEmote(p.entityId, id);
        });

        game.On<AnimatePacket>([&game](const AnimatePacket& p) {
            const auto ownId = game.Movement().runtimeId;
            const bool self = ownId != 0 && p.runtimeEntityId == ownId;
            if (p.actionId == AnimatePacketActionId::WakeUp) {
                if (self)
                    game.Player().WakeUp();
                else
                    game.Entities().WakePlayer(p.runtimeEntityId);
                return;
            }
            if (p.actionId == AnimatePacketActionId::SwingArm && !self) {
                std::optional<bool> offhand;
                if (game.Connection().Protocol() >= kAnimateHandProtocol && p.hand <= 1)
                    offhand = p.hand == 1;
                game.Entities().Swing(p.runtimeEntityId, offhand);
            }
            if (p.actionId == AnimatePacketActionId::CriticalHit ||
                p.actionId == AnimatePacketActionId::MagicCriticalHit) {
                entity::Entity e;
                if (!game.Entities().Find(p.runtimeEntityId, e))
                    return;
                session::ParticleEvent pe;
                pe.name = p.actionId == AnimatePacketActionId::CriticalHit
                              ? "minecraft:critical_hit_emitter"
                              : "minecraft:magic_critical_hit_emitter";
                pe.x = e.pos.x;
                pe.y = e.pos.y + 1.0;
                pe.z = e.pos.z;
                game.Events().PushParticle(std::move(pe));
            }
        });

        game.On<EntityEventPacket>([&game](const EntityEventPacket& p) {
            auto& entities = game.Entities();
            const auto ownId = game.Movement().runtimeId;
            const bool self = ownId != 0 && p.runtimeEntityId == ownId;

            if (p.eventId == EntityEventPacketEventId::ArrowShake)
                entities.ArrowShake(p.runtimeEntityId);
            if (p.eventId == EntityEventPacketEventId::KineticDamageDealt) {
                if (!self) {
                    entities.SpearHit(p.runtimeEntityId);
                } else {
                    const auto& equipment = game.Carried().inventory;
                    const int slot = std::clamp(equipment.selected, 0, 8);
                    if (game.Carried().useOffhand)
                        entities.LocalSpearHit(equipment.offhand.name, inventory::kOffhand);
                    else
                        entities.LocalSpearHit(equipment.hotbar[slot].name, slot);
                }
            }
            if (p.eventId == EntityEventPacketEventId::HurtAnimation && !self)
                entities.Hurt(p.runtimeEntityId);
            if (p.eventId == EntityEventPacketEventId::Jump && !self)
                entities.Jump(p.runtimeEntityId);
            if (p.eventId == EntityEventPacketEventId::DeathAnimation && !self)
                entities.Die(p.runtimeEntityId);

            if (p.eventId == EntityEventPacketEventId::ArmSwing && !self)
                entities.Swing(p.runtimeEntityId);
            if (p.eventId == EntityEventPacketEventId::VibrationDetected)
                entities.DetectVibration(p.runtimeEntityId);
            if (p.eventId == EntityEventPacketEventId::EatGrassAnimation)
                entities.EatGrass(p.runtimeEntityId);
            if (p.eventId == EntityEventPacketEventId::ShakeWet ||
                p.eventId == EntityEventPacketEventId::WetnessStop)
                entities.ShakeWetness(p.runtimeEntityId, p.eventId == EntityEventPacketEventId::ShakeWet);
            if (p.eventId == EntityEventPacketEventId::IronGolemOfferFlower ||
                p.eventId == EntityEventPacketEventId::IronGolemWithdrawFlower)
                entities.SetOfferFlower(p.runtimeEntityId,
                                        p.eventId == EntityEventPacketEventId::IronGolemOfferFlower);
        });

        game.On<UpdateAttributesPacket>([&game](const UpdateAttributesPacket& p) {
            auto& player = game.Player();

            if (game.Movement().runtimeId == 0 || p.runtimeEntityId != game.Movement().runtimeId) {
                for (const PlayerAttributesEntry& a : p.attributes) {
                    game.Entities().SetAttribute(p.runtimeEntityId, a.name, a.min, a.current, a.max);
                    if (a.name == "minecraft:health")
                        game.Entities().SetHealth(p.runtimeEntityId, a.current);
                }
                return;
            }
            {
                auto effects = game.Player().EffectsAt(game.Movement().LastAuthTick());
                if (!p.attributes.empty())
                    player.pendingAttributeUpdates.push_back({p.tick, p.attributes, std::move(effects)});
                for (const PlayerAttributesEntry& a : p.attributes) {
                    // The movement consumer compares stamped values with its
                    // saved frame before deciding whether live prediction
                    // should be replaced. Health and other actor data remain
                    // immediately available to their existing consumers.
                    if (!game.Player().IsMovementAttribute(a.name))
                        player.ownAttributes[a.name] = a.current;
                }
            }
            for (const PlayerAttributesEntry& a : p.attributes) {
                if (a.name == "minecraft:health") {
                    const bool recent =
                        std::chrono::steady_clock::now() - player.lastHurtAt < std::chrono::milliseconds(250);
                    if (player.lastHealth >= 0.0f && a.current < player.lastHealth - 0.01f &&
                        a.current > 0.0f && !recent)
                        game.Player().NoteHurt();
                    player.lastHealth = a.current;
                    if (a.current > 0.0f && player.deathPending) {
                        player.deathPending = false;
                        player.deathCause.clear();
                    } else if (a.current <= 0.0f) {
                        player.deathPending = true;
                    }
                }
            }
        });

        game.On<EntityEventPacket>([&game](const EntityEventPacket& p) {
            auto& motion = game.Movement();
            auto& player = game.Player();

            if (motion.runtimeId != 0 && p.runtimeEntityId == motion.runtimeId &&
                p.eventId == EntityEventPacketEventId::ChargedItem)
                player.chargedItemUseReset = true;
            if (motion.runtimeId != 0 && p.runtimeEntityId == motion.runtimeId &&
                p.eventId == EntityEventPacketEventId::HurtAnimation)
                game.Player().NoteHurt();
            if (motion.runtimeId != 0 && p.runtimeEntityId == motion.runtimeId &&
                p.eventId == EntityEventPacketEventId::DeathAnimation) {
                Log("bedrock", "own death animation");
                if (player.lastHealth <= 0.01f)
                    player.deathPending = true;
            }
        });

        game.On<EntityEventPacket>([&game](const EntityEventPacket& p) {
            auto& motion = game.Movement();

            const char* event = nullptr;
            const char* direct = nullptr;
            switch (p.eventId) {
            case EntityEventPacketEventId::HurtAnimation:
                event = "hurt";
                break;
            case EntityEventPacketEventId::DeathAnimation:
                event = "death";
                break;
            case EntityEventPacketEventId::ElderGuardianCurse:
                event = "elderguardian.curse";
                break;
            case EntityEventPacketEventId::EatingItem:
                event = "eat";
                break;
            case EntityEventPacketEventId::WitchDrinkPotion:
                event = "drink";
                break;
            case EntityEventPacketEventId::PlayerAddXpLevels:
                direct = "random.levelup";
                break;
            case EntityEventPacketEventId::CreeperPrimeFuse:
                direct = "random.fuse";
                break;
            case EntityEventPacketEventId::ConsumeTotem:
                direct = "random.totem";
                break;
            default:
                break;
            }
            if (!event && !direct)
                return;
            session::SoundRequest r;
            const bool self = motion.runtimeId != 0 && p.runtimeEntityId == motion.runtimeId;
            if (self && (p.eventId == EntityEventPacketEventId::EatingItem))
                return;
            if (self) {
                r.entityType = "minecraft:player";
                r.x = motion.pose.x;
                r.y = motion.pose.y;
                r.z = motion.pose.z;
            } else {
                entity::Entity e;
                if (!game.Entities().Find(p.runtimeEntityId, e))
                    return;
                r.entityType = e.type;
                r.x = static_cast<float>(e.pos.x);
                r.y = static_cast<float>(e.pos.y);
                r.z = static_cast<float>(e.pos.z);
                r.baby = e.Has(entity::flag::Baby);
            }
            if (direct) {
                r.kind = session::SoundRequest::Kind::Named;
                r.name = direct;
                r.entityType.clear();
            } else {
                r.kind = session::SoundRequest::Kind::Level;
                r.name = event;
            }
            game.Events().PushSound(std::move(r));
        });

        game.On<SpawnParticleEffectPacket>([&game](const SpawnParticleEffectPacket& p) {
            session::ParticleEvent pe;
            pe.name = p.particleName;
            if (p.molangVariables)
                pe.molang = *p.molangVariables;
            pe.x = p.position.x;
            pe.y = p.position.y;
            pe.z = p.position.z;
            game.Events().PushParticle(std::move(pe));
        });

        game.On<EntityEventPacket>([&game](const EntityEventPacket& p) {
            auto& motion = game.Movement();

            if (p.eventId != EntityEventPacketEventId::ConsumeTotem)
                return;
            glm::dvec3 at{motion.pose.x, motion.pose.y - 0.72, motion.pose.z}; // local pose is eye position
            if (motion.runtimeId != 0 && p.runtimeEntityId == motion.runtimeId) {
                game.World().screenAnimation = {session::ScreenAnimation::kTotem,
                                                std::chrono::steady_clock::now()};
            } else {
                entity::Entity e;
                if (!game.Entities().Find(p.runtimeEntityId, e))
                    return;
                at = {e.pos.x, e.pos.y + 0.9, e.pos.z};
            }
            session::ParticleEvent pe;
            pe.event = 20065;
            pe.x = at.x;
            pe.y = at.y;
            pe.z = at.z;
            game.Events().PushParticle(std::move(pe));
        });

        game.On<SetEntityLinkPacket>([&game](const SetEntityLinkPacket& p) {
            ApplyEntityLink(game, p.link);
        });
    }

    void bedrock::Handlers::ApplyEntityLink(GameSession& game, const Link& link) {
        auto& motion = game.Movement();
        const int64_t rider = link.riderEntityId == 0 ? motion.uniqueId : link.riderEntityId;
        const int64_t vehicle = link.type == 0 ? 0 : link.riddenEntityId;
        if (rider == motion.uniqueId && rider != 0) {
            motion.ridingUid = vehicle;
            motion.ridingDriver = link.type == 1;
        } else if (rider != 0) {
            game.Entities().SetBedrockVehicle(rider, vehicle);
        }
        if (PERLIN_ENV("PERLIN_NETWORK_DEBUG"))
            Log("bedrock", "link rider={} vehicle={} type={}", rider, vehicle, int(link.type));
    }
}
