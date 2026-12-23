#include "world/movement/java/1.8.9/Physics.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include "client/systems/model/ActorRegistry.hpp"
#include "client/systems/model/ProjectileMotion.hpp"
#include "client/systems/model/SpearTiming.hpp"
#include "util/Angles.hpp"
#include "util/ThreadPool.hpp"
#include "util/SimClock.hpp"
#include "world/movement/StatusEffect.hpp"

#include <optional>

#include "client/systems/model/EntityMotion.hpp"
namespace perlin::entity {
    namespace {
        double NowMs() {
            return std::chrono::duration<double, std::milli>(SimClock::Now().time_since_epoch()).count();
        }
        constexpr double kPickupMs = 160.0;
        constexpr double kDeathMs = 1100.0;
    }

    EntityTracker::EntityTracker() : actors(std::make_unique<ActorRegistry>()) {}
    EntityTracker::~EntityTracker() = default;

    void EntityTracker::Clear() {
        std::lock_guard lock(mutex);
        InvalidateOrderLocked();
        std::vector<const Entity*>().swap(snapshotOrder);
        std::vector<const Entity*>().swap(collisionCandidates);
        actors->clear();
        byUnique.clear();
        pendingBedrockRides.clear();
        localServerAnimations.clear();
        localProps = {};
        localPropText = {};
        localSpearRecoil = {};
        localSpearItem = {};
        localSpearSlot = -1;
        localEmote = {};
    }

    void EntityTracker::PlayServerAnimation(std::span<const uint64_t> targets, uint64_t localRuntimeId,
                                            const std::shared_ptr<const ServerAnimation>& animation) {
        constexpr size_t maxStates = 32;
        const auto play = [&](ServerAnimations& states) {
            std::erase_if(states, [&](const auto& state) {
                return state->controller == animation->controller && state->animation == animation->animation;
            });
            if (states.size() == maxStates)
                states.erase(states.begin());
            states.push_back(animation);
        };

        std::lock_guard lock(mutex);
        for (const uint64_t id : targets) {
            if (id != 0 && id == localRuntimeId)
                play(localServerAnimations);
            else if (const auto actor = actors->byRuntime.find(id); actor != actors->byRuntime.end())
                play(actor->second.serverAnimations);
        }
    }

    ServerAnimations EntityTracker::LocalServerAnimations() const {
        std::lock_guard lock(mutex);
        return localServerAnimations;
    }

    void EntityTracker::CopyLocalPresentation(Entity& self) const {
        std::lock_guard lock(mutex);
        self.serverAnimations = localServerAnimations;
        self.props = localProps;
        self.propText = localPropText;
        self.emote = localEmote;
    }

    bool EntityTracker::StartLocalEmote(emotes::Id id) {
        std::lock_guard lock(mutex);
        return localEmote.Start(id, SimClock::Now());
    }

    bool EntityTracker::StartRemoteEmote(uint64_t rid, emotes::Id id) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (!rid || rid == selfRuntime || it == actors->byRuntime.end())
            return false;
        Entity& actor = it->second;
        if (!actor.isPlayer || actor.javaEdition || actor.isSelf || actor.dying || actor.localOnly)
            return false;
        return actor.emote.Start(id, SimClock::Now());
    }

    void EntityTracker::ClearServerAnimations() {
        std::lock_guard lock(mutex);
        localServerAnimations.clear();
        localEmote = {};
        for (auto& [id, actor] : actors->byRuntime) {
            actor.serverAnimations.clear();
            actor.emote = {};
        }
    }

    void EntityTracker::AttachSkinLocked(Entity& e) {
        if (!e.isPlayer)
            return;
        const auto it = skins.find(e.uuid);
        if (it != skins.end())
            e.skin = it->second;
    }

    void EntityTracker::UnindexLocked(const Entity& e) const {
        const auto it = byUnique.find(e.uniqueId);
        if (it != byUnique.end() && it->second == e.runtimeId)
            byUnique.erase(it);
    }

    void EntityTracker::EraseActorLocked(uint64_t rid) {
        if (const auto it = actors->byRuntime.find(rid); it != actors->byRuntime.end()) {
            UnindexLocked(it->second);
            InvalidateOrderLocked();
            actors->destroy(it->second);
        }
    }

    Entity& EntityTracker::PrepareSpawnLocked(uint64_t rid, int64_t uid, const std::string& type,
                                              const std::string& uuid) {
        collisionDirty = true;
        if (const auto previous = byUnique.find(uid); previous != byUnique.end() && previous->second != rid)
            EraseActorLocked(previous->second);
        // A retained corpse has already been unindexed by Remove(). A new spawn
        // supersedes it, even when the server assigns a different runtime ID.
        for (auto handle : actors->world.view<ActorRegistry::Retained>()) {
            const auto& actor = actors->world.get<ActorRegistry::Actor>(handle);
            if (actor.uniqueId == uid) {
                EraseActorLocked(actor.runtimeId);
            }
        }
        if (const auto existing = actors->byRuntime.find(rid);
            existing != actors->byRuntime.end() && existing->second.uniqueId == uid &&
            existing->second.type == type && existing->second.uuid == uuid && !existing->second.dying &&
            !existing->second.localOnly)
            return existing->second;
        EraseActorLocked(rid);
        auto& e = actors->create(rid);
        actors->assignType(e, type);
        e.uniqueId = uid;
        e.spawnSerial = NextSpawnSerial();
        if (const auto pending = pendingBedrockRides.find(uid); pending != pendingBedrockRides.end()) {
            e.vehicleUid = pending->second;
            pendingBedrockRides.erase(pending);
        }
        return e;
    }

    void EntityTracker::AddPlayer(uint64_t rid, int64_t uid, const std::string& uuid, const std::string& name,
                                  glm::dvec3 feetPos, float pitch, float yaw, float headYaw, uint64_t flags,
                                  const std::string& mainHand, bool javaEdition) {
        std::lock_guard lock(mutex);
        Entity& e = PrepareSpawnLocked(rid, uid, "minecraft:player", uuid);
        e.isPlayer = true;
        e.javaEdition = javaEdition;
        e.uuid = uuid;
        e.name = name;
        e.pos = feetPos;
        e.pitch = motion::SignedPitch(pitch);
        e.yaw = yaw;
        e.headYaw = headYaw;
        e.prevPos = e.pos;
        e.prevPitch = e.pitch;
        e.prevYaw = e.yaw;
        e.prevHeadYaw = e.headYaw;
        e.lerp.steps = 0;
        e.hasQueued = false;
        e.haveNet = false;
        if (!e.flagsKnown || flags != 0)
            e.flags = flags;
        e.mainHand = mainHand;
        e.mainHandAux = 0;
        e.mainHandCrossbow = {};
        e.mainHandHeadTexture.clear();
        e.isSelf = rid == selfRuntime && rid != 0;
        ReviveLocked(e);
        ++e.moveSerial;
        byUnique[uid] = rid;
        AttachSkinLocked(e);
    }

    void EntityTracker::AddEntity(uint64_t rid, int64_t uid, const std::string& type, glm::dvec3 feetPos,
                                  float pitch, float yaw, float headYaw, uint64_t flags, float scale,
                                  int variant, int markVariant, int color, bool javaEdition) {
        std::lock_guard lock(mutex);
        Entity& e = PrepareSpawnLocked(rid, uid, type);
        e.javaEdition = javaEdition;
        if (!javaEdition && motion::Profile(type)) {
            // AddActor can resynchronise an existing runtime ID.
            e.projHaveServer = e.projBlocked = e.projGrounded = e.arrowStopped = e.flightKnown = false;
            e.projMotionFresh = false;
            e.projWaterTicks = 0;
            e.arrowShakeTicks = e.projTicksSince = e.projMotionAge = 0;
            e.projCorrection = e.vel = glm::dvec3(0);
            e.onGround = false;
        }
        if (type == "minecraft:tnt" && e.fuseTicks < 0)
            e.fuseTicks = 80;
        if (type == "minecraft:tnt" || type == "minecraft:falling_block") {
            e.fallHaveServer = true;
            e.fallLastServer = feetPos;
            e.fallTicksSince = 0;
            e.fallCorrection = glm::dvec3(0.0);
            e.fallServerGrounded = e.fallMotionFresh = false;
            e.onGround = false;
        }
        e.isPlayer = type == "minecraft:player";
        e.pos = feetPos;
        e.pitch = motion::SignedPitch(pitch);
        e.yaw = yaw;
        e.headYaw = headYaw;
        e.prevPos = e.pos;
        e.prevPitch = e.pitch;
        e.prevYaw = e.yaw;
        e.prevHeadYaw = e.headYaw;
        e.lerp.steps = 0;
        e.hasQueued = false;
        e.haveNet = true;
        e.netPos = e.pos;
        e.netPitch = e.pitch;
        e.netYaw = e.yaw;
        e.netHeadYaw = e.headYaw;
        if (!e.flagsKnown || flags != 0)
            e.flags = flags;
        e.scale = scale;
        e.variant = variant;
        e.markVariant = markVariant;
        e.color = color;
        if (!e.javaEdition)
            motion::RepairTntContact(e, itemCollider, terrain);
        ++e.moveSerial;
        ReviveLocked(e);
        byUnique[uid] = rid;
    }

    void EntityTracker::AddItem(uint64_t rid, int64_t uid, glm::dvec3 pos, const std::string& name, int count,
                                int aux, uint32_t blockRuntimeId, bool enchanted,
                                const std::string& headTexture) {
        std::lock_guard lock(mutex);
        Entity& e = PrepareSpawnLocked(rid, uid, "minecraft:item");
        e.isItem = true;
        e.pos = e.prevPos = pos;
        e.itemName = name;
        e.itemHeadTexture = headTexture;
        e.itemCount = count;
        e.itemAux = aux;
        e.itemBlock = blockRuntimeId;
        e.itemEnchanted = enchanted;
        e.scale = 1.0f;
        ++e.moveSerial;
        byUnique[uid] = rid;
        actors->world.remove<ActorRegistry::Pickup>(actors->byRuntime.at(rid).handle);
    }

    bool EntityTracker::UpsertLocalActor(uint64_t rid, const LocalActor& actor) {
        std::lock_guard lock(mutex);
        if (!IsLocalActorId(rid) || !ValidLocalActor(actor))
            return false;
        const auto uid = static_cast<int64_t>(rid);
        auto it = actors->byRuntime.find(rid);
        if ((it != actors->byRuntime.end() && !it->second.localOnly) ||
            (byUnique.contains(uid) && byUnique.at(uid) != rid))
            return false;
        const bool fresh = it == actors->byRuntime.end() || it->second.type != actor.type;
        auto& stored = it == actors->byRuntime.end() ? actors->create(rid) : it->second;
        Entity& e = stored;
        if (fresh) {
            collisionDirty = true;
            e = Entity{};
            actors->assignType(stored, actor.type);
            e.spawnSerial = NextSpawnSerial();
        }
        e.runtimeId = rid;
        e.uniqueId = uid;
        e.localOnly = true;
        e.prevPos = fresh ? glm::dvec3(actor.x, actor.y, actor.z) : e.pos;
        e.prevPitch = fresh ? actor.pitch : e.pitch;
        e.prevYaw = fresh ? actor.yaw : e.yaw;
        e.prevHeadYaw = fresh ? actor.headYaw : e.headYaw;
        e.pos = {actor.x, actor.y, actor.z};
        e.yaw = actor.yaw;
        e.pitch = actor.pitch;
        e.headYaw = actor.headYaw;
        e.variant = actor.variant;
        e.markVariant = actor.markVariant;
        e.color = actor.color;
        e.scale = actor.scale;
        e.nameTag = actor.nameTag;
        e.onGround = actor.onGround;
        e.molangVariables.assignSorted(actor.variables);
        e.moveSerial++;
        e.lerp.steps = 0;
        e.hasQueued = false;
        e.haveNet = false;
        // Local actors are visual only: they cannot be raycast, attacked or ridden on the server.
        e.boxSent = true;
        e.boxWidth = e.boxHeight = 0;
        byUnique[uid] = rid;
        return true;
    }

    bool EntityTracker::RemoveLocalActor(uint64_t rid) {
        std::lock_guard lock(mutex);
        auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end() || !it->second.localOnly)
            return false;
        EraseActorLocked(rid);
        return true;
    }

    void EntityTracker::RemoveRuntime(uint64_t rid) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        EraseActorLocked(rid);
    }

    void EntityTracker::Remove(int64_t uid) {
        std::lock_guard lock(mutex);
        std::erase_if(pendingBedrockRides, [uid](const auto& ride) {
            return ride.first == uid || ride.second == uid;
        });
        const auto it = byUnique.find(uid);
        if (it == byUnique.end())
            return;
        const auto actor = actors->byRuntime.find(it->second);
        if (actor == actors->byRuntime.end()) {
            byUnique.erase(it);
            return;
        }

        const auto handle = actor->second.handle;
        if (actors->world.all_of<ActorRegistry::Pickup>(handle)) {
            return;
        }

        byUnique.erase(it);
        const auto* death = actors->world.try_get<ActorRegistry::Death>(handle);
        if (death && actor->second.dying && NowMs() < death->startMs + kDeathMs) {
            actors->world.emplace_or_replace<ActorRegistry::Retained>(handle);
            return;
        }

        InvalidateOrderLocked();
        actors->destroy(actor->second);
    }

    void EntityTracker::ReviveLocked(Entity& e) {
        e.dying = false;
        actors->world.remove<ActorRegistry::Death, ActorRegistry::Retained>(
            actors->byRuntime.at(e.runtimeId).handle);
    }

    void EntityTracker::MarkDyingLocked(Entity& e) {
        // Bedrock cushions break in place even when the server sends a mob death event.
        if (!e.javaEdition && e.type == "minecraft:cushion") {
            return;
        }
        if (!e.dying) {
            actors->world.emplace_or_replace<ActorRegistry::Death>(actors->byRuntime.at(e.runtimeId).handle,
                                                                   NowMs());
            e.dying = true;
        }
    }

    void EntityTracker::StepCorpsesLocked() const {
        auto retained = actors->world.view<ActorRegistry::Retained>();
        if (retained.empty()) {
            return;
        }
        const double now = NowMs();
        for (auto handle : retained) {
            const auto* death = actors->world.try_get<ActorRegistry::Death>(handle);
            if (!death || now >= death->startMs + kDeathMs) {
                InvalidateOrderLocked();
                actors->destroy(actors->world.get<ActorRegistry::Actor>(handle));
            }
        }
    }

    void EntityTracker::SetVehicle(int64_t riderUid, int64_t vehicleUid,
                                   std::optional<JavaPassengerSeat> seat) {
        std::lock_guard lock(mutex);
        const auto u = byUnique.find(riderUid);
        if (u == byUnique.end())
            return;
        const auto it = actors->byRuntime.find(u->second);
        if (it == actors->byRuntime.end())
            return;

        it->second.vehicleUid = vehicleUid;
        it->second.javaSeat = seat;
    }

    void EntityTracker::SetBedrockVehicle(int64_t riderUid, int64_t vehicleUid) {
        std::lock_guard lock(mutex);
        if (const auto rider = byUnique.find(riderUid); rider != byUnique.end()) {
            if (auto* e = FindLocked(rider->second)) {
                e->vehicleUid = vehicleUid;
                return;
            }
        }
        if (vehicleUid == 0) {
            pendingBedrockRides.erase(riderUid);
        } else {
            // Spawn packets may carry links before their riders have arrived.
            if (pendingBedrockRides.size() >= 4096)
                pendingBedrockRides.clear();
            pendingBedrockRides[riderUid] = vehicleUid;
        }
    }

    void EntityTracker::SetRiderSeatOffset(uint64_t rid, const std::array<float, 3>& offset) {
        std::lock_guard lock(mutex);
        if (auto* e = FindLocked(rid); e && e->isPlayer)
            e->riderSeatOffset = offset;
    }

    void EntityTracker::ApplyRiderRotation(uint64_t rid, const BedrockRiderRotation& rotation) {
        std::lock_guard lock(mutex);
        if (auto* e = FindLocked(rid); e && e->isPlayer)
            e->riderRotation.Merge(rotation);
    }

    Entity* EntityTracker::FindLocked(uint64_t rid) {
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return nullptr;
        return &it->second;
    }

    void EntityTracker::SetFlags(uint64_t rid, uint64_t flags) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if ((entity->flags ^ flags) & flag::Stackable)
                collisionDirty = true;
            entity->flags = flags;
            entity->flagsKnown = true;
        }
    }

    void EntityTracker::SetFlagsExtended(uint64_t rid, uint64_t flags) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->flagsExtended = flags;
    }

    void EntityTracker::SetCrawling(uint64_t rid, bool crawling) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->crawling = crawling;
    }

    void EntityTracker::SetScale(uint64_t rid, float scale) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->scale = scale;
    }

    void EntityTracker::SetBoundingBox(uint64_t rid, float width, float height) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (width >= 0.0f)
                entity->boxWidth = width;
            if (height >= 0.0f)
                entity->boxHeight = height;
            entity->boxSent = true;
        }
    }

    void EntityTracker::SetNameTag(uint64_t rid, const std::string& nameTag) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            entity->nameTag = nameTag;
            entity->nameTagKnown = true;
        }
    }

    void EntityTracker::SetAlwaysShowNameTag(uint64_t rid, bool alwaysShow) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->alwaysShowNameTag = alwaysShow;
    }

    void EntityTracker::SetScoreTag(uint64_t rid, const std::string& scoreTag) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->scoreTag = scoreTag;
    }

    void EntityTracker::SetVariant(uint64_t rid, std::optional<int> variant, std::optional<int> markVariant,
                                   std::optional<int> color) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (variant)
                entity->variant = *variant;
            if (markVariant)
                entity->markVariant = *markVariant;
            if (color)
                entity->color = *color;
        }
    }

    void EntityTracker::SetHealth(uint64_t rid, float health) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            entity->health = health;
            if (health <= 0.0f && !entity->isItem)
                MarkDyingLocked(*entity);
            else if (health > 0.0f &&
                     !actors->world.all_of<ActorRegistry::Retained>(actors->byRuntime.at(rid).handle))
                ReviveLocked(*entity);
        }
    }

    void EntityTracker::SetAttribute(uint64_t rid, const std::string& name, float min, float value,
                                     float max) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (entity->attributes.size() < 64 || entity->attributes.contains(name))
                entity->attributes.Set(name, {min, value, max});
        }
    }

    void EntityTracker::SetTarget(uint64_t rid, int64_t targetUid) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->targetUid = targetUid;
    }

    void EntityTracker::SetOwner(uint64_t rid, int64_t ownerUid) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->ownerUid = ownerUid;
    }

    void EntityTracker::Die(uint64_t rid) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            MarkDyingLocked(*entity);
    }

    void EntityTracker::SetHeld(uint64_t rid, const std::string& item, int aux,
                                const std::string& headTexture, CrossbowState crossbow) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (entity->mainHand != item)
                entity->spearRecoil = {};
            entity->mainHand = item;
            entity->mainHandAux = aux;
            entity->mainHandCrossbow = crossbow;
            entity->mainHandHeadTexture = headTexture;
        }
    }

    void EntityTracker::SetOffHand(uint64_t rid, const std::string& item, int aux,
                                   const std::string& headTexture, CrossbowState crossbow) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (entity->offHand != item)
                entity->offhandSpearRecoil = {};
            entity->offHand = item;
            entity->offHandAux = aux;
            entity->offHandCrossbow = crossbow;
            entity->offHandHeadTexture = headTexture;
        }
    }

    void EntityTracker::SetArmor(uint64_t rid, int slot, const std::string& item, int64_t color,
                                 bool enchanted) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (slot >= 0 && slot < 4) {
                entity->armor[slot] = item;
                entity->armorColor[slot] = color;
                entity->armorEnchanted[slot] = !item.empty() && enchanted;
            }
        }
    }

    void EntityTracker::Jump(uint64_t rid) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid); entity && entity->isPlayer)
            entity->jumpSerial++;
    }

    void EntityTracker::Hurt(uint64_t rid) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid))
            entity->hurtSerial++;
    }

    void EntityTracker::Swing(uint64_t rid, std::optional<bool> offhand) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            entity->swingSerial++;
            entity->swingOffhand = offhand;
        }
    }

    void EntityTracker::SetSwingEffect(uint64_t rid, int effectId, int amplifier,
                                       std::optional<int32_t> duration) {
        SwingEffect Entity::* effect;
        switch (effectId) {
        case 3:
            effect = &Entity::swingHaste;
            break;
        case 4:
            effect = &Entity::swingFatigue;
            break;
        case 26:
            effect = &Entity::swingConduit;
            break;
        default:
            return;
        }
        std::lock_guard lock(mutex);
        auto* entity = FindLocked(rid);
        if (!entity || !entity->isPlayer)
            return;

        auto& current = entity->*effect;
        if (!duration) {
            current = {};
            return;
        }
        if (*duration < -1 || *duration == 0 || amplifier < 0)
            return;

        amplifier = std::min(amplifier, 255);

        using EffectTicks = std::chrono::duration<int32_t, std::ratio<1, 20>>;
        const auto now = SimClock::Now();
        const auto forever = SimClock::clock::time_point::max();
        const physics::bds::StatusEffectValue incoming{amplifier, *duration};
        if (current.AmplifierAt(now) >= 0) {
            const auto remaining = current.expires == forever
                                       ? -1
                                       : std::chrono::ceil<EffectTicks>(current.expires - now).count();
            const physics::bds::StatusEffectValue active{current.amplifier, remaining};
            if (physics::bds::MergeStatusEffect(active, incoming) == active)
                return;
        }
        current = {amplifier, *duration == -1 ? forever : now + EffectTicks(*duration)};
    }

    void EntityTracker::SpearHit(uint64_t rid) {
        std::lock_guard lock(mutex);
        if (auto* entity = FindLocked(rid)) {
            if (perlin::bedrock::FindSpear(entity->mainHand))
                entity->spearRecoil.Hit(SimClock::Now());
            else if (perlin::bedrock::FindSpear(entity->offHand))
                entity->offhandSpearRecoil.Hit(SimClock::Now());
        }
    }

    void EntityTracker::LocalSpearHit(std::string_view item, int slot) {
        const auto* spear = perlin::bedrock::FindSpear(item);
        if (!spear)
            return;
        std::lock_guard lock(mutex);
        if (slot != localSpearSlot || spear->item != localSpearItem)
            localSpearRecoil = {};
        localSpearSlot = slot;
        localSpearItem = spear->item;
        localSpearRecoil.Hit(SimClock::Now());
    }

    perlin::bedrock::SpearRecoil EntityTracker::LocalSpearRecoil(std::string_view item, int slot) const {
        std::lock_guard lock(mutex);
        return slot == localSpearSlot && item == localSpearItem ? localSpearRecoil
                                                                : perlin::bedrock::SpearRecoil{};
    }

    void EntityTracker::SetProperty(uint64_t rid, const std::string& key, float value) {
        std::lock_guard lock(mutex);
        if (rid && rid == selfRuntime)
            localProps.Set(key, value);
        if (auto* entity = FindLocked(rid))
            entity->props.Set(key, value);
    }

    void EntityTracker::SetPropertyText(uint64_t rid, const std::string& key, const std::string& text) {
        std::lock_guard lock(mutex);
        if (rid && rid == selfRuntime)
            localPropText.Set(key, text);
        if (auto* entity = FindLocked(rid))
            entity->propText.Set(key, text);
    }

    void EntityTracker::SetSkin(const std::string& uuid, std::shared_ptr<const SkinData> skin, bool listed) {
        std::lock_guard lock(mutex);
        if (listed || skins.contains(uuid))
            skins[uuid] = skin;
        for (auto& [rid, e] : actors->byRuntime)
            if (e.isPlayer && e.uuid == uuid)
                e.skin = skin;
    }

    void EntityTracker::RemoveSkin(const std::string& uuid) {
        std::lock_guard lock(mutex);
        skins.erase(uuid);
    }

    bool EntityTracker::Find(uint64_t rid, Entity& out) const {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return false;
        out = it->second;
        return true;
    }

    bool EntityTracker::FindUnique(int64_t uid, Entity& out) const {
        std::lock_guard lock(mutex);
        const auto u = byUnique.find(uid);
        if (u == byUnique.end())
            return false;
        const auto it = actors->byRuntime.find(u->second);
        if (it == actors->byRuntime.end())
            return false;
        out = it->second;
        return true;
    }

    void EntityTracker::SetSelf(uint64_t rid, const std::string& uuid) {
        std::lock_guard lock(mutex);
        if (selfRuntime != rid) {
            localProps = {};
            localPropText = {};
            localEmote = {};
            if (const auto old = actors->byRuntime.find(selfRuntime); old != actors->byRuntime.end())
                old->second.isSelf = false;
            localSpearRecoil = {};
            localSpearItem = {};
            localSpearSlot = -1;
        }
        selfRuntime = rid;
        selfUuid = uuid;
        const auto it = actors->byRuntime.find(rid);
        if (it != actors->byRuntime.end())
            it->second.isSelf = true;
    }

    void EntityTracker::SetViewer(uint64_t rid, glm::dvec3 feet) {
        std::lock_guard lock(mutex);
        viewerRuntime = rid;
        viewerFeet = feet;
    }

    void EntityTracker::Pickup(uint64_t rid, uint64_t collector) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        auto& item = it->second;
        if (!item.isItem) {
            EraseActorLocked(rid);
            return;
        }
        if (!actors->world.all_of<ActorRegistry::Pickup>(item.handle)) {
            actors->world.emplace<ActorRegistry::Pickup>(item.handle, collector, NowMs(), item.pos);
        }
    }

    void EntityTracker::stepPickupsLocked() const {
        auto pickups = actors->world.view<ActorRegistry::Pickup>();
        if (pickups.empty()) {
            return;
        }
        const double now = NowMs();
        for (const auto handle : pickups) {
            auto& item = actors->world.get<ActorRegistry::Actor>(handle);
            const auto& pickup = pickups.get<ActorRegistry::Pickup>(handle);
            const double t = (now - pickup.startMs) / kPickupMs;
            if (t >= 1.0) {
                UnindexLocked(item);
                InvalidateOrderLocked();
                actors->destroy(item);
                continue;
            }

            glm::dvec3 target = pickup.from;
            constexpr glm::dvec3 offset{0.0, 0.5, 0.0};
            if (viewerRuntime != 0 && pickup.collector == viewerRuntime) {
                target = viewerFeet + offset;
            } else if (const auto collector = actors->byRuntime.find(pickup.collector);
                       collector != actors->byRuntime.end()) {
                target = collector->second.pos + offset;
            }
            item.pos = pickup.from + (target - pickup.from) * (t * t);
            item.scale = static_cast<float>(1.0 - t);
        }
    }

    void EntityTracker::Visit(const std::function<void(const Entity&)>& visit) const {
        std::lock_guard lock(mutex);
        for (const auto& [rid, e] : actors->byRuntime)
            visit(e);
    }

    std::optional<BossStatus> EntityTracker::nearestBoss(glm::dvec3 viewer, double radius) const {
        std::lock_guard lock(mutex);
        double nearest = radius * radius;
        const Entity* selected = nullptr;
        actors->visitBosses([&](const Entity& actor) {
            const auto offset = actor.pos - viewer;
            const double distance = glm::dot(offset, offset);
            if (distance <= nearest) {
                nearest = distance;
                selected = &actor;
            }
        });
        if (!selected) {
            return std::nullopt;
        }

        const auto kind = selected->type == "minecraft:wither" ? BossKind::Wither : BossKind::EnderDragon;
        float maximum = kind == BossKind::Wither ? 300.f : 200.f;
        if (const auto health = selected->attributes.find("minecraft:health");
            health != selected->attributes.end() && health->second.max > 0) {
            maximum = health->second.max;
        }
        const float health = selected->health >= 0 ? selected->health : maximum;
        return BossStatus{selected->runtimeId, kind, selected->nameTag,
                          std::clamp(health / maximum, 0.f, 1.f)};
    }

    void EntityTracker::RefreshSnapshotOrderLocked() const {
        if (snapshotOrder.size() == actors->byRuntime.size())
            return;
        InvalidateOrderLocked();
        snapshotOrder.reserve(actors->byRuntime.size());
        for (const auto& [rid, e] : actors->byRuntime)
            snapshotOrder.push_back(&e);
    }

    void EntityTracker::Snapshot(std::vector<Entity>& out, ThreadPool* helpers) const {
        std::lock_guard lock(mutex);
        stepPickupsLocked();
        StepCorpsesLocked();
        out.resize(actors->byRuntime.size());
        if (!helpers || out.size() < 512) {
            size_t i = 0;
            for (const auto& [rid, e] : actors->byRuntime)
                out[i++] = e;
            return;
        }
        RefreshSnapshotOrderLocked();
        // No worker takes the tracker lock or modifies the map. The caller
        // drains ranges too, even if the pool is occupied with startup work.
        helpers->ParallelFor(
            out.size(),
            [&](size_t i) {
                out[i] = *snapshotOrder[i];
            },
            (out.size() + 511) / 512);
    }

    void EntityTracker::SnapshotCollision(std::vector<CollisionActor>& out, bool includeMobs) const {
        std::lock_guard lock(mutex);
        stepPickupsLocked();
        StepCorpsesLocked();
        size_t i = 0;
        const auto copy = [&](const Entity& e) {
            if (i == out.size())
                out.emplace_back();
            if (CopyCollisionActor(e, out[i], includeMobs))
                ++i;
        };
        if (actors->byRuntime.size() < 64) {
            for (const auto& [rid, e] : actors->byRuntime)
                copy(e);
        } else {
            RefreshSnapshotOrderLocked();
            // Retain a conservative subset for ordinary movement. Read positions,
            // dimensions, edition and death state live. Riptide needs every mob.
            if (!includeMobs && collisionDirty) {
                collisionCandidates.clear();
                for (const Entity* e : snapshotOrder)
                    if (e->Has(flag::Stackable) || e->type == "minecraft:falling_block" ||
                        e->type == "minecraft:cushion" || e->type == "minecraft:boat")
                        collisionCandidates.push_back(e);
                collisionDirty = false;
            }
            for (const Entity* e : includeMobs ? snapshotOrder : collisionCandidates)
                copy(*e);
        }
        out.resize(i);
    }

    void EntityTracker::SnapshotJavaCollisionBoxes(int64_t ridingUid, std::vector<physics::Box>& out,
                                                   java::Version version) const {
        const bool modern = version != java::Version::Release189;
        std::lock_guard lock(mutex);
        out.clear();
        for (const auto& [rid, e] : actors->byRuntime) {
            if (!e.javaEdition || e.dying || e.localOnly || rid == selfRuntime ||
                (ridingUid != 0 && e.uniqueId == ridingUid))
                continue;
            const bool solid = e.type == "minecraft:boat" || e.type == "minecraft:chest_boat" ||
                               e.type == "minecraft:shulker";
            if (version == java::Version::Release1201 && e.boxSent && solid) {
                const double radius = e.boxWidth * 0.5;
                out.push_back({e.pos.x - radius, e.pos.y, e.pos.z - radius, e.pos.x + radius,
                               e.pos.y + e.boxHeight, e.pos.z + radius});
            } else if (auto box =
                           physics::java189::SolidEntityBox(e.type, e.pos.x, e.pos.y, e.pos.z, modern)) {
                out.push_back(*box);
            }
        }
    }

    std::vector<Entity> EntityTracker::Snapshot() const {
        std::vector<Entity> out;
        Snapshot(out);
        return out;
    }

    size_t EntityTracker::Count() const {
        std::lock_guard lock(mutex);
        return actors->byRuntime.size();
    }
}
namespace perlin::entity {
    void EntityTracker::SetSleeping(uint64_t rid, bool sleeping, bool playerFlag) {
        SetBedState(rid, playerFlag ? std::nullopt : std::optional(sleeping),
                    playerFlag ? std::optional(sleeping) : std::nullopt, std::nullopt);
    }

    void EntityTracker::SetBedState(uint64_t rid, std::optional<bool> actorAsleep,
                                    std::optional<bool> playerAsleep, std::optional<glm::ivec3> position) {
        std::lock_guard lock(mutex);
        Entity* e = FindLocked(rid);
        if (!e)
            return;
        e->sleepExt = actorAsleep.value_or(e->sleepExt);
        e->sleepPlayer = playerAsleep.value_or(e->sleepPlayer);
        const bool asleep = e->sleepExt || e->sleepPlayer;
        if (e->sleeping && !asleep)
            e->bedPosition.reset();
        else if (position)
            e->bedPosition = position;
        e->sleeping = asleep;
    }

    void EntityTracker::WakePlayer(uint64_t rid) {
        std::lock_guard lock(mutex);
        if (auto* e = FindLocked(rid); e && e->isPlayer) {
            e->sleeping = e->sleepExt = e->sleepPlayer = false;
            e->bedPosition.reset();
        }
    }

    void EntityTracker::SetSpectator(int64_t uid, bool spectator) {
        std::lock_guard lock(mutex);
        const auto it = byUnique.find(uid);
        if (it == byUnique.end())
            return;
        if (auto* e = FindLocked(it->second); e && e->isPlayer)
            e->spectator = spectator;
    }
}
