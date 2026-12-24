#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/multiplayer/HudItemConvert.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"
#include "client/systems/multiplayer/bedrock/Emote.hpp"
#include "client/systems/multiplayer/bedrock/handlers/HandlerSupport.hpp"
#include "network/Stream.hpp"
#include "client/selftest/SelfTestGlobals.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/selftest/ItemFixtures.hpp"
#include "client/selftest/MovementProtocolFixtures.hpp"
#include "network/bedrock/PacketHeader.hpp"
#include "util/Json.hpp"
#include "util/SimClock.hpp"

#include <map>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>

#include "client/selftest/HandlerChecks.hpp"
namespace perlin::selftest::handler {
    int failures = 0;

    void Check(bool ok, const char* what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", what);
            failures++;
        }
    }

}
namespace {
    using namespace perlin::selftest::handler;
    void MountedPlayerPackets() {
        using namespace perlin;
        using namespace proto;
        bedrock::GameSession session;
        session.BeginReplayMode("mount", 7, kBedrockProtocol);

        AddEntityPacket mount;
        mount.runtimeId = 8;
        mount.uniqueId = 28;
        mount.entityType = "minecraft:boat";
        mount.position = {10, 64, 20};
        mount.yaw = 90;
        auto& link = mount.links.emplace_back();
        link.riddenEntityId = 28;
        link.riderEntityId = 29;
        link.type = 2;
        Inject(session, mount);

        AddPlayerPacket rider;
        rider.runtimeId = 9;
        rider.uniqueId = 29;
        rider.username = "Passenger";
        rider.position = {12, 64, 20};
        rider.headYaw = 40;
        Inject(session, rider);
        entity::Entity actor, boat;
        Check(session.Entities().Find(9, actor) && actor.vehicleUid == 28 && !actor.riderSeatOffset,
              "a spawn-time link attaches a player once the rider arrives");
        Check(session.Entities().Find(8, boat), "the mount exists for the passenger pose");
        boat.prevPos = {11, 65, 21};
        boat.prevYaw = 0;
        std::vector<entity::Entity> actors{boat, actor};
        entity::EntityRenderer renderer{selftest::G().uiAssets, selftest::G().mcFont,
                                        selftest::G().blockRegistry, selftest::G().serverPacks,
                                        selftest::G().materials};
        renderer.ResolveSeats(actors, true);
        Check(actors[1].pos == actor.pos && actors[1].riderRootYOffset == -3 &&
                  actors[1].Has(entity::flag::Riding) && actors[1].yaw == actor.headYaw,
              "without seat metadata, the native pose preserves the player's server position");

        entity::Entity carrier = actor;
        carrier.vehicleUid = 0;
        carrier.pos = {-29.5, 42.87, 8.5};
        carrier.prevPos = {-7.5, 47.37, -1.5};
        entity::Entity tnt;
        tnt.type = "minecraft:tnt";
        tnt.vehicleUid = carrier.uniqueId;
        for (bool native : {false, true}) {
            actors = {carrier, tnt};
            renderer.ResolveSeats(actors, native);
            Check(glm::distance(actors[1].pos, glm::dvec3(-29.5, 44, 8.5)) < 0.0001 &&
                      glm::distance(actors[1].prevPos, glm::dvec3(-7.5, 48.5, -1.5)) < 0.0001,
                  "player-carried TNT follows the projectile centre above full blocks and slabs");
        }

        SetEntityDataPacket data;
        data.runtimeEntityId = 9;
        auto& seat = data.metadata.emplace_back();
        seat.key = MetadataDictionaryEntryKey::RiderSeatPosition;
        seat.type = MetadataDictionaryEntryType::Vec3F;
        const Vec3F offset{0.25f, 1.5f, 0.75f};
        seat.value.emplace<4>().emplace<Vec3F>(offset);
        Inject(session, data);
        Check(session.Entities().Find(9, actor) && actor.riderSeatOffset == std::array{0.25f, 1.5f, 0.75f},
              "the server's seat is tracked on the remote rider");
        actors = {boat, actor};
        renderer.ResolveSeats(actors, true);
        Check(glm::distance(actors[1].pos, glm::dvec3(9.25, 63.87999, 20.25)) < 1e-5 &&
                  glm::distance(actors[1].prevPos, glm::dvec3(11.25, 64.87999, 21.75)) < 1e-5,
              "native rider feet follow both sampled positions and angles of the vehicle");
        actors = {boat, actor};
        renderer.ResolveSeats(actors, false);
        Check(actors[1].riderRootYOffset == 0 && actors[1].pos == renderer.SeatPosition(boat),
              "the classic rendering setting retains the previous seat calculation");
        data.runtimeEntityId = 7;
        Inject(session, data);
        Check(session.Movement().ownSeatOffset == std::array{0.25f, 1.5f, 0.75f},
              "the local player decodes the same seat metadata");

        SetEntityDataPacket rotation;
        rotation.runtimeEntityId = 9;
        auto& lock = rotation.metadata.emplace_back();
        lock.key = MetadataDictionaryEntryKey::RiderRotationLocked;
        lock.type = MetadataDictionaryEntryType::Byte;
        lock.value.emplace<4>().emplace<1>(1);
        Inject(session, rotation);
        rotation.runtimeEntityId = 7;
        Inject(session, rotation);
        rotation.metadata.clear();
        for (const auto& [key, angle] :
             {std::pair{MetadataDictionaryEntryKey::RiderSeatRotationOffset, -90.0f},
              std::pair{MetadataDictionaryEntryKey::RiderMaxRotation, 50.0f}}) {
            auto& field = rotation.metadata.emplace_back();
            field.key = key;
            field.type = MetadataDictionaryEntryType::Float;
            field.value.emplace<4>().emplace<float>(angle);
        }
        Inject(session, rotation);
        Check(session.Movement().ownRiderRotation.ViewYaw(90, 90, 0) == 50,
              "local camera clamp uses the seat offset and limit across partial metadata updates");
        rotation.runtimeEntityId = 9;
        Inject(session, rotation);
        Check(session.Entities().Find(9, actor), "the remote rider receives the rotation update");
        actors = {boat, actor};
        renderer.ResolveSeats(actors, true);
        Check(actors[1].yaw == 0 && actors[1].prevYaw == -90 && actors[1].headYaw == actor.headYaw,
              "a locked remote rider follows the offset seat heading and keeps the transmitted head pose");
        actors = {boat, actor};
        renderer.ResolveSeats(actors, false);
        Check(actors[1].yaw == boat.yaw, "the classic boat pose uses the existing heading");

        SetEntityLinkPacket dismount;
        dismount.link = link;
        dismount.link.type = 0;
        Inject(session, dismount);
        Check(session.Entities().Find(9, actor) && actor.vehicleUid == 0,
              "the dismount packet detaches the player even if seat metadata remains");
    }

    void HeldMapPackets() {
        using namespace perlin;
        constexpr int64_t mapId = -0x5012345678LL;
        bedrock::GameSession session;
        session.BeginReplayMode("held-map", 7, kBedrockProtocol);
        int requests = 0;
        session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& bytes) {
            if (id != proto::MapInfoRequestPacket::kId)
                return;
            ++requests;
            proto::MapInfoRequestPacket packet;
            net::ReadStream stream(bytes.data(), bytes.size());
            Check(proto::Read(stream, packet) && stream.remaining() == 0 && packet.mapId == mapId &&
                      packet.clientPixels.empty(),
                  "a held-map request sends the full map ID without client terrain pixels");
        });
        proto::ItemRegistryPacket registry;
        proto::ItemstatesEntry definition;
        definition.name = "minecraft:filled_map";
        definition.runtimeId = 24;
        registry.itemstates.push_back(definition);
        Inject(session, registry);

        proto::InventorySlotPacket slot;
        slot.windowId = proto::WindowIDVarint::Inventory;
        slot.item.networkId = 24;
        slot.item.count = 1;
        proto::ItemExtraDataWithoutBlockingTick extra;
        extra.hasNbt = proto::ItemExtraDataWithoutBlockingTickHasNbt::True;
        extra.nbt.emplace();
        extra.nbt->version = 1;
        extra.nbt->nbt.bytes = {10, 0, 0, 4, 8, 0, 'm', 'a', 'p', '_', 'u', 'u', 'i', 'd'};
        net::WriteStream nbt(extra.nbt->nbt.bytes);
        nbt.le(mapId);
        uint8_t end = 0;
        nbt.u8(end);
        slot.item.extra = std::move(extra);
        Inject(session, slot);
        const auto item = ToHudItem(session.Carried().inventory.hotbar[0]);
        Check(item.mapId == mapId, "the held item keeps the 64-bit Bedrock map UUID");

        session.RequestMapIfMissing(mapId);
        session.RequestMapIfMissing(mapId);
        Check(requests == 1, "rendering an uncached map throttles repeated map requests");
        proto::ClientboundMapItemDataPacket data;
        data.mapId = mapId;
        data.scale = 1;
        data.width = data.height = 1;
        data.xOffset = 127;
        data.yOffset = 2;
        data.pixels = std::vector<int32_t>{std::bit_cast<int32_t>(uint32_t{0xFF443322})};
        data.trackedObjects.emplace();
        data.decorations = std::vector<proto::MapDecoration>{
            {proto::MapDecorationType::MarkerWhite, 12, 0xF0, 0x40, "", -1}};
        Inject(session, data);
        const auto received = session.ServerUi().Map(mapId);
        Check(received && received->pixels.size() == 128 * 128 && received->pixels[383] == 0xFF223344u &&
                  received->pixels[384] == 0,
              "a partial Bedrock map packet updates the right texel and preserves its RGB channels");
        Check(received && received->markers.size() == 1 && received->markers[0].x == -16 &&
                  received->markers[0].rotation == 12,
              "locator map decorations retain signed positions and their rotation");
        session.RequestMapIfMissing(mapId);
        Check(requests == 1, "cached map pixels satisfy the held map request");
        session.Observers().SetSentTap({});
    }

    void PlayerJumpPackets() {
        using namespace perlin;
        using namespace proto;
        bedrock::GameSession session;
        session.BeginReplayMode("jump", 7, kBedrockProtocol);
        session.Entities().AddPlayer(8, 28, "jump-player", "Player", {0, 64, 0}, 0, 0, 0, 0, "");
        EntityEventPacket jump;
        jump.runtimeEntityId = 8;
        jump.eventId = EntityEventPacketEventId::Jump;
        Inject(session, jump);
        entity::Entity actor;
        Check(session.Entities().Find(8, actor) && actor.jumpSerial == 1,
              "a Bedrock jump event reaches the remote player gait");
        Inject(session, jump);
        Check(session.Entities().Find(8, actor) && actor.jumpSerial == 2,
              "successive Bedrock jumps remain distinguishable");

        session.Entities().SetFlags(8, entity::flag::Sprinting);
        MovePlayerPacket move;
        move.runtimeId = 8;
        move.mode = MovePlayerPacketMode::Normal;
        for (int i = 0; i < 3; ++i) {
            move.position = {float(i), 65.62f, 0};
            move.onGround = true;
            Inject(session, move);
            Check(session.Entities().Find(8, actor) && !actor.jumpGait, "landing ends the jump gait");
            move.position.y += 0.42f;
            move.onGround = false;
            Inject(session, move);
            Check(session.Entities().Find(8, actor) && actor.jumpGait && actor.jumpSerial == 2,
                  "sprint takeoff is visible without a new jump event");
        }
        move.onGround = true;
        Inject(session, move);
        move.onGround = false;
        move.position.y -= 0.3f;
        Inject(session, move);
        Check(session.Entities().Find(8, actor) && !actor.jumpGait, "running off a ledge is not a jump");
        move.mode = MovePlayerPacketMode::Teleport;
        move.teleport.emplace();
        move.position.y += 4;
        Inject(session, move);
        Check(session.Entities().Find(8, actor) && !actor.jumpGait, "teleport clears inferred jump gait");
    }

    void ProjectilePackets() {
        using namespace perlin;
        bedrock::GameSession session;
        session.BeginReplayMode("projectile", 7, kBedrockProtocol);
        constexpr int64_t ownerId = (1LL << 54) + 1;
        proto::MetadataDictionaryEntry owner;
        owner.key = proto::MetadataDictionaryEntryKey::OwnerEid;
        owner.type = proto::MetadataDictionaryEntryType::Long;
        owner.value.emplace<4>().emplace<8>(ownerId);
        proto::AddEntityPacket spawn;
        spawn.entityType = "minecraft:arrow";
        spawn.runtimeId = 8;
        spawn.uniqueId = 27;
        spawn.position = {2, 65.5f, 4};
        spawn.velocity = {3, 0, 0};
        spawn.metadata.push_back(owner);
        Inject(session, spawn);
        entity::Entity arrow;
        Check(session.Entities().Find(8, arrow) && arrow.ownerUid == ownerId &&
                  arrow.pos == glm::dvec3(2, 65.5, 4) && arrow.vel == glm::dvec3(3, 0, 0),
              "arrow spawn preserves the full owner ID, origin and velocity");
        proto::EntityEventPacket shake;
        shake.runtimeEntityId = 8;
        shake.eventId = proto::EntityEventPacketEventId::ArrowShake;
        Inject(session, shake);
        Check(session.Entities().Find(8, arrow) && arrow.arrowShakeTicks == 7 && arrow.vel == glm::dvec3(0),
              "impact stops a spawned arrow");
        proto::MotionPredictionHintsPacket hint;
        hint.entityRuntimeId = 8;
        hint.velocity = {-1, 0, 0};
        Inject(session, hint);
        Check(session.Entities().Find(8, arrow) && !arrow.arrowStopped && arrow.arrowShakeTicks == 0 &&
                  arrow.vel == glm::dvec3(-1, 0, 0),
              "a moving hint supersedes the impact");
    }

    void PlayerSwingPackets() {
        using namespace perlin;
        using namespace proto;
        for (const int protocol : {2193, 2225, kBedrockProtocol}) {
            bedrock::GameSession session;
            session.BeginReplayMode("swing", 7, protocol);
            session.Entities().AddPlayer(8, 28, "swing-player", "Player", {0, 64, 0}, 0, 0, 0, 0,
                                         "minecraft:diamond_sword");
            session.Entities().SetOffHand(8, "minecraft:diamond_spear");
            AnimatePacket swing;
            swing.runtimeEntityId = 8;
            swing.actionId = AnimatePacketActionId::SwingArm;
            entity::Entity actor;
            const net::context::ScopedSettings context({protocol, -1});
            for (const uint8_t hand : {0, 1, 2}) {
                swing.hand = hand;
                Inject(session, swing);
                const auto expected =
                    protocol >= 2225 && hand <= 1 ? std::optional<bool>{hand == 1} : std::nullopt;
                Check(session.Entities().Find(8, actor) && actor.swingSerial == hand + 1u &&
                          actor.swingOffhand == expected,
                      "remote swings preserve the wire hand only when the protocol carries a valid value");
            }
        }
    }

    void PlayerSwingEffects() {
        using namespace perlin;
        using namespace proto;
        bedrock::GameSession session;
        session.BeginReplayMode("swing-effects", 7, kBedrockProtocol);
        session.Entities().AddPlayer(8, 28, "swing-player", "Player", {0, 64, 0}, 0, 0, 0, 0, "");
        SimClock::EnterVirtual();
        MobEffectPacket effect;
        effect.runtimeEntityId = 8;
        effect.eventId = MobEffectPacketEventId::Add;
        effect.effectId = 3;
        effect.amplifier = 1;
        effect.duration = 20;
        Inject(session, effect);
        SimClock::Advance(25);
        effect.eventId = MobEffectPacketEventId::Update;
        effect.amplifier = 0;
        effect.duration = 100;
        Inject(session, effect);
        effect.eventId = MobEffectPacketEventId::Add;
        effect.effectId = 26;
        effect.amplifier = 3;
        effect.duration = -1;
        Inject(session, effect);
        effect.effectId = 4;
        effect.amplifier = 2;
        Inject(session, effect);
        entity::Entity actor;
        const auto now = SimClock::Now();
        Check(session.Entities().Find(8, actor) && actor.swingHaste.AmplifierAt(now) == 1 &&
                  actor.swingConduit.AmplifierAt(now) == 3 && actor.swingFatigue.AmplifierAt(now) == 2,
              "remote haste, conduit power and mining fatigue retain their separate amplifiers");
        SimClock::Advance(975);
        Check(actor.swingHaste.AmplifierAt(SimClock::Now()) == -1 &&
                  actor.swingConduit.AmplifierAt(SimClock::Now()) == 3,
              "a weaker update does not extend an existing effect, and infinite effects do not expire");
        effect.eventId = MobEffectPacketEventId::Remove;
        effect.effectId = 26;
        Inject(session, effect);
        Check(session.Entities().Find(8, actor) && actor.swingConduit.AmplifierAt(SimClock::Now()) == -1 &&
                  actor.swingFatigue.AmplifierAt(SimClock::Now()) == 2,
              "removing one remote swing effect leaves the other effects active");
        SimClock::ExitVirtual();
    }

    void SpearImpactPackets() {
        using namespace perlin;
        using namespace proto;
        constexpr int slot = 0;
        constexpr auto spear = "minecraft:wooden_spear";
        bedrock::GameSession session;
        session.BeginReplayMode("spear", 7, kBedrockProtocol);
        session.Entities().AddPlayer(8, 28, "spear-player", "Spear", {0, 64, 0}, 0, 0, 0, 0, spear);
        session.Entities().AddPlayer(9, 29, "other-player", "Other", {0, 64, 0}, 0, 0, 0, 0, spear);
        EntityEventPacket hit;
        hit.runtimeEntityId = 8;
        hit.eventId = EntityEventPacketEventId::KineticDamageDealt;
        Inject(session, hit);

        entity::Entity actor;
        Check(session.Entities().Find(8, actor) && actor.spearRecoil.Age(SimClock::Now()) >= 0,
              "kinetic damage starts recoil on the packet's spear wielder");
        Check(session.Entities().Find(9, actor) && actor.spearRecoil.Age(SimClock::Now()) < 0,
              "kinetic damage leaves another spear wielder alone");
        session.Entities().SetHeld(8, "minecraft:stick");
        Check(session.Entities().Find(8, actor) && actor.spearRecoil.Age(SimClock::Now()) < 0,
              "switching weapons clears a remote recoil");
        session.Entities().SetOffHand(8, spear);
        Inject(session, hit);
        Check(session.Entities().Find(8, actor) && actor.offhandSpearRecoil.Age(SimClock::Now()) >= 0 &&
                  actor.spearRecoil.Age(SimClock::Now()) < 0,
              "kinetic damage recoils the remote offhand when it holds the spear");
        session.Entities().SetOffHand(8, "minecraft:stick");
        Check(session.Entities().Find(8, actor) && actor.offhandSpearRecoil.Age(SimClock::Now()) < 0,
              "switching the remote offhand clears its recoil");

        ItemRegistryPacket registry;
        ItemstatesEntry item;
        item.name = spear;
        item.runtimeId = 5;
        registry.itemstates.push_back(item);
        Inject(session, registry);
        InventorySlotPacket held;
        held.windowId = static_cast<WindowIDVarint>(WindowID::Inventory);
        held.container = FullContainerName{};
        held.container->containerId = ContainerSlotType::HotbarAndInventory;
        held.slot = slot;
        held.item.networkId = item.runtimeId;
        held.item.count = 1;
        held.item.hasStackId = true;
        held.item.stackId = 29;
        held.item.extra = ItemExtraDataWithoutBlockingTick{};
        Inject(session, held);
        hit.runtimeEntityId = 7;
        Inject(session, hit);
        Check(session.Entities().LocalSpearRecoil(spear, slot).Age(SimClock::Now()) >= 0 &&
                  session.Entities().LocalSpearRecoil(spear, slot + 1).Age(SimClock::Now()) < 0,
              "local kinetic damage applies only to the spear slot selected on impact");
        held.windowId = WindowIDVarint::Offhand;
        held.container->containerId = ContainerSlotType::Offhand;
        Inject(session, held);
        session.Carried().useOffhand = true;
        Inject(session, hit);
        Check(session.Entities().LocalSpearRecoil(spear, inventory::kOffhand).Age(SimClock::Now()) >= 0 &&
                  session.Entities().LocalSpearRecoil(spear, slot).Age(SimClock::Now()) < 0,
              "offhand kinetic damage is scoped to the offhand slot even with matching spears");
    }

    struct InventoryRig {
        perlin::bedrock::GameSession session;
        std::vector<perlin::proto::ItemStackRequest> requests;

        explicit InventoryRig(int protocol = perlin::kBedrockProtocol) {
            using namespace perlin;
            session.BeginReplayMode("inventory", 7, protocol);
            session.Observers().SetSentTap([this](uint32_t id, const std::vector<uint8_t>& bytes) {
                if (id != proto::ItemStackRequestPacket::kId)
                    return;
                proto::ItemStackRequestPacket packet;
                net::ReadStream stream(bytes.data(), bytes.size());
                Check(proto::Read(stream, packet) && stream.remaining() == 0,
                      "inventory request encodes fully");
                for (const auto& request : packet.requests)
                    requests.push_back(request);
            });
            proto::ItemRegistryPacket registry;
            proto::ItemstatesEntry item;
            item.name = "minecraft:arrow";
            item.runtimeId = 5;
            registry.itemstates.push_back(item);
            item.name = "minecraft:saddle";
            item.runtimeId = 6;
            registry.itemstates.push_back(item);
            Inject(session, registry);
        }

        ~InventoryRig() {
            session.Observers().SetSentTap({});
        }

        void Open(perlin::proto::WindowType type) {
            perlin::proto::ContainerOpenPacket packet;
            packet.windowId = static_cast<perlin::proto::WindowID>(1);
            packet.windowType = type;
            Inject(session, packet);
        }

        void Store(int window, perlin::proto::ContainerSlotType type, int slot, int count, int stackId) {
            using namespace perlin::proto;
            InventorySlotPacket packet;
            packet.windowId = static_cast<WindowIDVarint>(window);
            packet.container = FullContainerName{};
            packet.container->containerId = type;
            packet.slot = slot;
            packet.item.networkId = type == ContainerSlotType::HorseEquip && slot == 0 ? 6 : 5;
            packet.item.count = static_cast<uint16_t>(count);
            packet.item.hasStackId = true;
            packet.item.stackId = stackId;
            packet.item.extra = ItemExtraDataWithoutBlockingTick{};
            Inject(session, packet);
        }

        // An idle client accepts authoritative corrections starting at its initial request ID.
        void Respond(perlin::proto::ContainerSlotType type, int slot, int count, int stackId,
                     int32_t requestId = -3) {
            using namespace perlin::proto;
            ItemStackResponsePacket packet;
            ItemStackResponsesEntry response;
            response.status = ItemStackResponsesEntryStatus::Ok;
            response.requestId = requestId;
            response.containers.emplace();
            ItemStackResponsesEntryContainersEntry container;
            container.slotType.containerId = type;
            ItemStackResponsesEntryContainersEntrySlotsEntry entry;
            entry.slot = static_cast<uint8_t>(slot);
            entry.hotbarSlot = static_cast<uint8_t>(slot);
            entry.count = static_cast<uint8_t>(count);
            if (count > 0)
                entry.itemStackId = stackId;
            container.slots.push_back(entry);
            response.containers->push_back(container);
            packet.responses.push_back(response);
            Inject(session, packet);
        }
    };
}

namespace {
    // A server that gives a stack a new ID on every change and refuses any request naming an old one.
    struct StrictStacks {
        struct Stack {
            int count = 0;
            int32_t id = 0;
            int32_t request = 0;
        };
        std::map<std::pair<perlin::proto::ContainerSlotType, int>, Stack> slots;
        int32_t nextId = 1000;

        bool Named(const Stack& stack, int32_t quoted) const {
            return quoted < 0 ? stack.request == quoted : stack.id == quoted;
        }

        bool Apply(const perlin::proto::ItemStackRequest& request) {
            const auto before = slots;
            for (const auto& action : request.actions) {
                Stack& source = slots[{action.source.slotType.containerId, action.source.slot}];
                Stack& target = slots[{action.destination.slotType.containerId, action.destination.slot}];
                if (!Named(source, action.source.stackId) || !Named(target, action.destination.stackId) ||
                    source.count < action.count || target.count + action.count > 64) {
                    slots = before;
                    return false;
                }
                source.count -= action.count;
                target.count += action.count;
                for (Stack* changed : {&source, &target})
                    *changed = changed->count ? Stack{changed->count, nextId++, request.requestId} : Stack{};
            }
            return true;
        }
    };

    void SplitDrag() {
        using namespace perlin;
        using C = proto::ContainerSlotType;
        constexpr auto dragId = proto::ServerboundCursorItemDragPacket::kId;
        constexpr auto requestId = proto::ItemStackRequestPacket::kId;
        const std::vector<int> slots{18, 19, 20, 9, 10, 0, 8};
        const auto uiWindow = static_cast<int>(proto::WindowIDVarint::Ui);
        const auto hold = [&](InventoryRig& rig, StrictStacks& server) {
            rig.Store(uiWindow, C::Cursor, 0, 64, 20);
            server.slots[{C::Cursor, 0}] = {64, 20, 0};
        };
        const auto countAt = [](InventoryRig& rig, int slot) {
            const auto view = rig.session.Carried().inventory;
            return slot < inventory::kHotbarCount ? view.hotbar[slot].count
                                                  : view.main[slot - inventory::kHotbarCount].count;
        };

        for (int protocol : {2193, kBedrockProtocol}) {
            InventoryRig rig(protocol);
            StrictStacks server;
            hold(rig, server);
            std::vector<uint32_t> order;
            std::vector<uint8_t> markers;
            rig.session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& body) {
                if (id != dragId && id != requestId)
                    return;
                order.push_back(id);
                if (id == dragId) {
                    markers.insert(markers.end(), body.begin(), body.end());
                    return;
                }
                proto::ItemStackRequestPacket packet;
                net::ReadStream stream(body.data(), body.size());
                Check(proto::Read(stream, packet), "split drag: the requests decode");
                rig.requests = packet.requests;
            });
            rig.session.Inventory().Spread(slots, 0);
            if (protocol == kBedrockProtocol)
                Check(order == std::vector<uint32_t>{dragId, requestId, dragId} &&
                          markers == std::vector<uint8_t>{0, 1},
                      "split drag: one packet of requests goes out between the start and stop markers");
            else
                Check(order == std::vector<uint32_t>{requestId},
                      "split drag: versions without the marker only get the requests");
            Check(rig.requests.size() == slots.size() && std::ranges::all_of(rig.requests,
                                                                             [](const auto& r) {
                                                                                 return r.actions.size() == 1;
                                                                             }),
                  "split drag: every slot has a request of its own");
            Check(std::ranges::all_of(rig.requests,
                                      [&](const auto& r) {
                                          return server.Apply(r);
                                      }),
                  "split drag: a server that renames changed stacks accepts every request");
            Check(server.slots[{C::Cursor, 0}].count == 1 &&
                      std::ranges::all_of(slots,
                                          [&](int slot) {
                                              return countAt(rig, slot) == 9;
                                          }) &&
                      rig.session.Carried().inventory.cursor.count == 1,
                  "split drag: both sides end with the same stacks");
        }

        for (size_t refused : {size_t{0}, size_t{3}}) {
            InventoryRig rig;
            StrictStacks server;
            hold(rig, server);
            rig.session.Inventory().Spread(slots, 0);
            const auto requests = rig.requests;
            Check(requests.size() == slots.size(), "refused split drag: the requests are sent");
            proto::ItemStackResponsePacket reply;
            for (size_t i = 0; i < requests.size(); ++i) {
                proto::ItemStackResponsesEntry answer;
                answer.requestId = requests[i].requestId;
                answer.status = i < refused ? proto::ItemStackResponsesEntryStatus::Ok
                                            : proto::ItemStackResponsesEntryStatus::Error;
                if (i < refused)
                    answer.containers.emplace();
                reply.responses.push_back(answer);
            }
            Inject(rig.session, reply);
            int placed = 0;
            for (int slot : slots)
                placed += countAt(rig, slot);
            Check(placed == static_cast<int>(refused) * 9 &&
                      rig.session.Carried().inventory.cursor.count == 64 - placed &&
                      !rig.session.Inventory().Busy(),
                  "refused split drag: the stacks return to the last accepted request");
        }

        InventoryRig rig;
        StrictStacks server;
        rig.Open(proto::WindowType::Container);
        rig.Store(1, C::Container, 0, 40, 30);
        rig.Store(0, C::HotbarAndInventory, 0, 50, 31);
        rig.requests.clear();
        server.slots = {{{C::Container, 0}, {40, 30, 0}}, {{C::HotbarAndInventory, 0}, {50, 31, 0}}};
        rig.session.Inventory().ShiftClick(inventory::kChest0);
        Check(rig.requests.size() == 1 && rig.requests[0].actions.size() == 2 &&
                  server.Apply(rig.requests[0]),
              "quick move: a stack that fills two slots names itself by the request after the first");
    }
}

namespace perlin::selftest {
    int HandlerDispatch() {
        SplitDrag();
        handler::CheckLoginAndPlayer();
        MountedPlayerPackets();
        HeldMapPackets();
        ProjectilePackets();
        PlayerJumpPackets();
        SpearImpactPackets();
        PlayerSwingPackets();
        PlayerSwingEffects();
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            using C = proto::ContainerSlotType;
            InventoryRig rig(protocol);
            rig.Store(0, C::HotbarAndInventory, 0, 5, 13);
            rig.Store(119, C::Offhand, 0, 7, 26);
            proto::MobEquipmentPacket equipment;
            equipment.runtimeEntityId = 7;
            equipment.windowId = proto::WindowID::Inventory;
            equipment.slot = 0;
            equipment.selectedSlot = 2;
            equipment.item.networkId = 6;
            equipment.item.count = 1;
            equipment.item.hasStackId = true;
            equipment.item.stackId = 77;
            equipment.item.extra = proto::ItemExtraDataWithoutBlockingTick{};
            Inject(rig.session, equipment);
            Check(rig.session.Carried().inventory.selected == 2 &&
                      rig.session.Carried().inventory.hotbar[0].name == "minecraft:arrow" &&
                      rig.session.Carried().inventory.hotbar[0].count == 5,
                  "equipment: local Inventory update selects the slot without replacing item contents");
            equipment.windowId = static_cast<proto::WindowID>(119);
            equipment.selectedSlot = 4;
            Inject(rig.session, equipment);
            Check(rig.session.Carried().inventory.selected == 2 &&
                      rig.session.Carried().inventory.hotbar[0].count == 5 &&
                      rig.session.Carried().inventory.offhand.count == 7,
                  "equipment: local offhand equipment packet changes neither selection nor either hand");
            equipment.windowId = static_cast<proto::WindowID>(1);
            Inject(rig.session, equipment);
            Check(rig.session.Carried().inventory.selected == 2,
                  "equipment: other local equipment containers do not select the hotbar");
            equipment.windowId = proto::WindowID::Inventory;
            for (uint8_t slot : {uint8_t{9}, uint8_t{255}}) {
                equipment.selectedSlot = slot;
                Inject(rig.session, equipment);
                Check(rig.session.Carried().inventory.selected == 2,
                      "equipment: invalid selected slot is ignored instead of clamped");
            }
            equipment.runtimeEntityId = 8;
            equipment.selectedSlot = 3;
            Inject(rig.session, equipment);
            Check(rig.session.Carried().inventory.selected == 2,
                  "equipment: another actor cannot change local selection");
            for (int32_t request : {0, 1, 2, -2, -4}) {
                rig.Respond(C::HotbarAndInventory, 0, 1, 99, request);
                Check(rig.session.Carried().inventory.hotbar[0].count == 5 && rig.requests.empty(),
                      "inventory response: invalid and legacy IDs do not change ordinary inventory state");
            }
            rig.session.Inventory().ClickSlot(0, false);
            Check(rig.requests.size() == 1 && rig.requests[0].actions.size() == 1 &&
                      rig.requests[0].actions[0].source.stackId == 13,
                  "equipment: the next inventory request retains the authoritative slot's original stack ID");

            bedrock::GameSession noPlayer;
            equipment.runtimeEntityId = 7;
            Inject(noPlayer, equipment);
            Check(noPlayer.Carried().inventory.selected == 0,
                  "equipment: no local player means no local selection mutation");

            proto::PlayerHotbarPacket hotbar;
            hotbar.selectedSlot = 6;
            hotbar.windowId = static_cast<proto::WindowID>(119);
            hotbar.selectSlot = true;
            Inject(rig.session, hotbar);
            Check(rig.session.Carried().inventory.selected == 6,
                  "hotbar: selection accepts the packet's nonzero container identifier");
            for (uint32_t slot : {9u, 255u, 0xffffffffu}) {
                hotbar.selectedSlot = slot;
                Inject(rig.session, hotbar);
                Check(rig.session.Carried().inventory.selected == 6,
                      "hotbar: invalid unsigned selected slots are ignored instead of clamped");
            }
            hotbar.selectedSlot = 1;
            hotbar.selectSlot = false;
            Inject(rig.session, hotbar);
            Check(rig.session.Carried().inventory.selected == 6,
                  "hotbar: a packet without shouldSelectSlot cannot change selection");
            hotbar.selectSlot = true;
            Inject(noPlayer, hotbar);
            Check(noPlayer.Carried().inventory.selected == 0,
                  "hotbar: no local player means no selection mutation");
        }
        {
            using namespace perlin;
            bedrock::GameSession session;
            session.Entities().AddEntity(9, 90, "minecraft:armor_stand", {}, 0, 0, 0, 0, 1, 0, 0, 0);
            proto::SetEntityDataPacket packet;
            packet.runtimeEntityId = 9;
            auto& tag = packet.metadata.emplace_back();
            tag.key = proto::MetadataDictionaryEntryKey::ScoreTag;
            tag.type = proto::MetadataDictionaryEntryType::String;
            tag.value.emplace<4>().emplace<5>("13.5 ♥\n117ms 0 CPS");
            Inject(session, packet);
            entity::Entity actor;
            Check(session.Entities().Find(9, actor) && actor.scoreTag == "13.5 ♥\n117ms 0 CPS",
                  "score tag: actor metadata preserves the secondary nametag's text and newlines");
            tag.value.emplace<4>().emplace<5>("");
            Inject(session, packet);
            Check(session.Entities().Find(9, actor) && actor.scoreTag.empty(),
                  "score tag: an empty update removes the previous secondary nametag");
        }
        {
            using namespace perlin;
            using namespace proto;
            bedrock::GameSession session;
            session.BeginReplayMode("sleeping", 7, kBedrockProtocol);
            session.Entities().AddPlayer(9, 90, "sleeping-player", "Sleeper", {}, 0, 0, 0, 0, "");
            SetEntityDataPacket update;
            MetadataDictionaryEntry bed;
            bed.key = MetadataDictionaryEntryKey::PlayerBedPosition;
            bed.type = MetadataDictionaryEntryType::Vec3I;
            bed.value.emplace<4>().emplace<Vec3I>(Vec3I{-3, 64, 12});
            MetadataDictionaryEntry flags;
            flags.key = MetadataDictionaryEntryKey::FlagsExtended;
            flags.type = MetadataDictionaryEntryType::Long;
            flags.value.emplace<2>(static_cast<int64_t>(FlagsMetadataFlags2::Sleeping));
            update.metadata = {bed, flags};
            update.runtimeEntityId = 7;
            Inject(session, update);
            update.runtimeEntityId = 9;
            Inject(session, update);
            entity::Entity actor;
            const glm::ivec3 expected{-3, 64, 12};
            Check(session.Player().Sleeping() && session.Player().BedPosition() == expected &&
                      session.Entities().Find(9, actor) && actor.sleeping && actor.bedPosition == expected,
                  "sleeping metadata preserves the same bed coordinates for local and remote players");
            flags.value.emplace<2>(0);
            update.metadata = {flags, bed};
            Inject(session, update);
            update.runtimeEntityId = 7;
            Inject(session, update);
            Check(!session.Player().Sleeping() && !session.Player().BedPosition() &&
                      session.Entities().Find(9, actor) && !actor.sleeping && !actor.bedPosition,
                  "waking clears the bed association for local and remote players");

            flags.value.emplace<2>(static_cast<int64_t>(FlagsMetadataFlags2::Sleeping |
                                                        FlagsMetadataFlags2::PushTowardsClosestSpace));
            MetadataDictionaryEntry playerFlags;
            playerFlags.key = MetadataDictionaryEntryKey::PlayerFlags;
            playerFlags.type = MetadataDictionaryEntryType::Int;
            playerFlags.value.emplace<4>().emplace<3>(2);
            update.metadata = {flags, playerFlags, bed};
            Inject(session, update);
            update.runtimeEntityId = 9;
            Inject(session, update);

            AnimatePacket wake;
            wake.actionId = AnimatePacketActionId::WakeUp;
            wake.runtimeEntityId = 9;
            Inject(session, wake);
            Check(
                session.Entities().Find(9, actor) && !actor.sleeping && !actor.sleepExt &&
                    !actor.sleepPlayer && !actor.bedPosition && session.Player().Sleeping(),
                "remote wake animation clears only the addressed player's sleep state before metadata arrives");
            wake.runtimeEntityId = 7;
            Inject(session, wake);
            Check(!session.Player().Sleeping() && !session.Player().BedPosition() &&
                      session.Player().PushTowardsClosestSpace(),
                  "local wake animation clears sleep state and preserves unrelated actor flags");
            update.runtimeEntityId = 7;
            Inject(session, update);
            Check(session.Player().Sleeping() && session.Player().BedPosition() == expected,
                  "a new sleep state takes effect after a wake animation");
        }
        {
            using namespace perlin;
            using namespace proto;
            bedrock::GameSession session;
            AddPlayerPacket spawn;
            spawn.runtimeId = 91;
            spawn.uniqueId = 910;
            spawn.username = "Visible player";
            MetadataDictionaryEntry tag;
            tag.key = MetadataDictionaryEntryKey::Nametag;
            tag.type = MetadataDictionaryEntryType::String;
            tag.value.emplace<4>().emplace<5>("");
            MetadataDictionaryEntry flags;
            flags.key = MetadataDictionaryEntryKey::Flags;
            flags.type = MetadataDictionaryEntryType::Long;
            flags.value.emplace<1>(0);
            spawn.metadata = {flags, tag};
            Inject(session, spawn);
            entity::Entity actor;
            Check(session.Entities().Find(91, actor) && actor.NameAllowedByMetadata() &&
                      actor.NameTagText() == "Visible player",
                  "nametag: empty spawn metadata does not erase the player username");
            SetEntityDataPacket update;
            update.runtimeEntityId = 91;
            update.metadata = {tag};
            Inject(session, update);
            Check(session.Entities().Find(91, actor) && actor.NameTagText().empty(),
                  "nametag: a subsequent explicit empty update removes the tag");
            tag.value.emplace<4>().emplace<5>("Custom name");
            update.metadata = {tag};
            Inject(session, update);
            Check(session.Entities().Find(91, actor) && actor.NameTagText() == "Custom name",
                  "nametag: explicit name can be restored");
            flags.value.emplace<1>(static_cast<int64_t>(entity::flag::Invisible));
            update.metadata = {flags};
            Inject(session, update);
            Check(session.Entities().Find(91, actor) && actor.HiddenByMetadata() &&
                      !actor.NameAllowedByMetadata(),
                  "nametag: invisible player stays hidden");
            flags.value.emplace<1>(0);
            update.metadata = {flags};
            Inject(session, update);
            Check(session.Entities().Find(91, actor) && actor.NameAllowedByMetadata() &&
                      actor.NameTagText() == "Custom name",
                  "nametag: visibility returns without requiring show-name bits");

            spawn.gamemode = GameMode::Spectator;
            spawn.runtimeId = 93;
            spawn.uniqueId = 930;
            Inject(session, spawn);
            Check(session.Entities().Find(93, actor) && actor.spectator,
                  "spectator: a player can spawn in spectator mode");
            MovementProtocolTestAccess::SetUniqueId(session, 1);
            UpdatePlayerGameTypePacket mode;
            mode.playerUniqueId = 930;
            mode.gamemode = GameMode::Survival;
            Inject(session, mode);
            Check(session.Entities().Find(93, actor) && !actor.spectator,
                  "spectator: another player's mode change shows them again");
            mode.gamemode = GameMode::Spectator;
            Inject(session, mode);
            Check(session.Entities().Find(93, actor) && actor.spectator && !session.Spectator(),
                  "spectator: another player's mode never changes the local one");
            session.Entities().Remove(930);

            session.Entities().AddEntity(92, 920, "minecraft:armor_stand", {}, 0, 0, 0,
                                         entity::flag::Invisible, 0, 0, 0, 0);
            tag.value.emplace<4>().emplace<5>("Hologram");
            MetadataDictionaryEntry always;
            always.key = MetadataDictionaryEntryKey::AlwaysShowNametag;
            always.type = MetadataDictionaryEntryType::Byte;
            always.value.emplace<4>().emplace<1>(1);
            update.runtimeEntityId = 92;
            update.metadata = {tag, always};
            Inject(session, update);
            Check(session.Entities().Find(92, actor) && actor.HiddenByMetadata() &&
                      actor.NameAllowedByMetadata() && actor.NameTagText() == "Hologram",
                  "nametag: server can display text without displaying an invisible model");
            always.value.emplace<4>().emplace<1>(-1);
            update.metadata = {always};
            Inject(session, update);
            Check(session.Entities().Find(92, actor) && actor.NameAllowedByMetadata(),
                  "nametag: 0xff leaves the dedicated always-show state unchanged");
            always.value.emplace<4>().emplace<1>(0);
            update.metadata = {always};
            Inject(session, update);
            Check(session.Entities().Find(92, actor) && !actor.NameAllowedByMetadata(),
                  "nametag: removing always-show hides a text-only actor's tag");
            session.Entities().AddEntity(92, 921, "minecraft:armor_stand", {}, 0, 0, 0,
                                         entity::flag::Invisible, 0, 0, 0, 0);
            Check(session.Entities().Find(92, actor) && !actor.alwaysShowNameTag.has_value() &&
                      actor.NameTagText().empty(),
                  "nametag: reused runtime ID cannot inherit prior actor's label or display policy");
        }
        {
            perlin::proto::MetadataDictionaryEntry e;
            e.value.emplace<1>(7);
            double d = 0;
            Check(perlin::handlers::MetaNumber(e, d) && d == 7.0, "MetaNumber reads integer metadata");
            Check(perlin::handlers::SaneWorldPos(1, 2, 3), "sane position accepted");
            Check(!perlin::handlers::SaneWorldPos(1e9f, 0, 0), "huge position rejected");
            Check(!perlin::handlers::SaneWorldPos(0, std::nanf(""), 0), "nan rejected");
            perlin::proto::MovePlayerPacket move;
            move.position = {200000, 20000, -200000};
            Check(perlin::handlers::SanePlayerMove(move),
                  "MovePlayer accepts positions beyond the former local limits");
            move.position.x = 33554432.0f;
            Check(!perlin::handlers::SanePlayerMove(move), "MovePlayer position limit is exclusive");
            move.position.x = 0;
            move.headYaw = 33554432.0f;
            Check(perlin::handlers::SanePlayerMove(move), "MovePlayer head yaw limit is inclusive");
            move.headYaw = std::nextafter(move.headYaw, std::numeric_limits<float>::infinity());
            Check(!perlin::handlers::SanePlayerMove(move), "MovePlayer head yaw over the limit is rejected");
            Check(perlin::handlers::EqualsIgnoreCase("AbC", "aBc"), "case-insensitive equal");
            Check(!perlin::handlers::EqualsIgnoreCase("abc", "abd"), "different strings unequal");
            Check(!perlin::handlers::EqualsIgnoreCase("ab", "abc"), "different lengths unequal");
            perlin::proto::Uuid u{};
            u.bytes[0] = 0xab;
            u.bytes[15] = 0x01;
            const std::string key = perlin::handlers::UuidKey(u);
            Check(key.size() == 32 && key.substr(0, 2) == "ab" && key.substr(30) == "01", "uuid key format");
        }
        {
            bedrock::GameSession session;
            Check(session.World().Settings().difficulty == 2, "difficulty default");
            perlin::proto::SetDifficultyPacket diff;
            diff.difficulty = 3;
            Inject(session, diff);
            Check(session.World().Settings().difficulty == 3, "level handler: set_difficulty applied");

            perlin::proto::SetPlayerGameTypePacket gt;
            gt.gamemode = static_cast<decltype(gt.gamemode)>(1);
            Inject(session, gt);
            Check(session.GameType() == 1, "player-rule handler: set_player_game_type applied");
            perlin::proto::SetDefaultGameTypePacket defaultMode;
            defaultMode.gamemode = static_cast<decltype(defaultMode.gamemode)>(1);
            Inject(session, defaultMode);
            gt.gamemode = static_cast<decltype(gt.gamemode)>(5);
            Inject(session, gt);
            Check(session.GameType() == 1 && session.Player().MayFly() && session.Player().Instabuild(),
                  "default mode inherits Creative");
            defaultMode.gamemode = static_cast<decltype(defaultMode.gamemode)>(0);
            Inject(session, defaultMode);
            Check(session.GameType() == 0 && !session.Player().MayFly() && !session.Player().Instabuild(),
                  "default mode follows Survival");

            perlin::proto::SetTimePacket t;
            t.time = 6000;
            Inject(session, t);
            int64_t day = 0;
            int ticks = 0;
            Check(session.World().GetTime(day, ticks) && day == 0 && ticks >= 6000 && ticks < 6100,
                  "world-state handler: set_time applied");

            session.InjectIncoming(perlin::proto::SetDifficultyPacket::kId, {});
            Check(session.World().Settings().difficulty == 3, "truncated packet leaves state unchanged");
            session.InjectIncoming(0x7fffffff, {1, 2, 3});
            Check(session.World().Settings().difficulty == 3, "unknown packet id ignored");

            perlin::proto::SetDifficultyPacket again;
            again.difficulty = 0;
            Inject(session, again);
            Check(session.World().Settings().difficulty == 0, "later packet supersedes earlier state");
        }
        {
            using namespace perlin;
            bedrock::GameSession session;
            session.BeginReplayMode("emotes", 7, kBedrockProtocol);
            Check(!session.CanPlayEmotes(), "replays cannot initiate emotes");
            MovementProtocolTestAccess::ReplayTransport(session, false);
            Check(session.CanPlayEmotes(), "Bedrock gameplay enables the emote picker");
            MovementProtocolTestAccess::ReplayTransport(session, true);
            session.Entities().AddPlayer(8, 80, "remote", "Player", {}, 0, 0, 0, 0, "");
            entity::Entity actor;
            auto packet = bedrock::EmotePacketFor(8, emotes::kWave);
            packet.emoteId = "unknown";
            Inject(session, packet);
            Check(session.Entities().Find(8, actor) && actor.emote.id == emotes::Id::None,
                  "unknown emote IDs are ignored");
            Inject(session, bedrock::EmotePacketFor(8, emotes::kWave));
            Check(session.Entities().Find(8, actor) && actor.emote.id == emotes::Id::Wave,
                  "emote reaches the tracked player by runtime ID");
            session.Entities().AddPlayer(9, 90, "viewer", "Player", {}, 0, 0, 0, 0, "");
            proto::AnimateEntityPacket bridge{};
            bridge.animation = "animation.perlin.emote.wave";
            bridge.controller = emotes::kController;
            bridge.runtimeEntityIds = {7, 9};
            Inject(session, bridge);
            Check(session.Entities().Find(9, actor) && actor.emote.id == emotes::Id::Wave,
                  "bridge animation resolves a catalog clip for remote players");
            Inject(session, bedrock::EmotePacketFor(7, emotes::kWave));
            session.Entities().CopyLocalPresentation(actor);
            Check(actor.emote.id == emotes::Id::None, "server echo cannot start a local emote");
        }
        for (const auto version :
             {java::Version::Release189, java::Version::Release1122, java::Version::Release1201}) {
            java::GameSession session{version};
            session.BeginReplay("java", "00000000-0000-0000-0000-000000000001", 7);
            MovementProtocolTestAccess::ReplayTransport(session, false);
            Check(session.gameEdition() == SessionEdition::Java && !session.CanPlayEmotes(),
                  "Java gameplay disables the emote picker");
            session.PlayEmote(emotes::Id::Wave);
            entity::Entity self;
            session.Entities().CopyLocalPresentation(self);
            Check(self.emote.id == emotes::Id::None, "Java cannot start local emotes");
        }
        {
            using namespace perlin;
            bedrock::GameSession session;
            session.BeginReplayMode("animation", 7, kBedrockProtocol);
            session.Entities().AddEntity(9, 90, "minecraft:zombie", {}, 0, 0, 0, 0, 1, 0, 0, 0);
            proto::AnimateEntityPacket animation;
            animation.animation = "animation.test.wave";
            animation.stopCondition = "query.any_animation_finished";
            animation.controller = "test";
            animation.nextState = "default";
            animation.blendOutTime = .25f;
            animation.runtimeEntityIds = {90, 7, 9};
            Inject(session, animation);
            entity::Entity actor;
            const auto local = session.Entities().LocalServerAnimations();
            Check(session.Entities().Find(9, actor) && local.size() == 1 && actor.serverAnimations == local,
                  "AnimateEntity is delivered to local and remote actors by runtime ID");
            Check(!local.empty() && local.front()->animation == animation.animation && local.front()->stop &&
                      local.front()->controller == animation.controller &&
                      local.front()->nextState == animation.nextState &&
                      local.front()->blendOutTime == animation.blendOutTime,
                  "AnimateEntity preserves the clip, transition and blend parameters");

            animation.blendOutTime = std::numeric_limits<float>::infinity();
            Inject(session, animation);
            Check(session.Entities().LocalServerAnimations() == local,
                  "AnimateEntity with a nonfinite blend does not replace playback");
        }
        {
            bedrock::GameSession session;
            session.Entities().AddItem(7, 70, {1, 2, 3}, "minecraft:stone", 1, 0, 0, false);
            perlin::proto::TakeItemEntityPacket take;
            take.itemRuntimeId = 7;
            take.takerRuntimeId = 99;
            Inject(session, take);
            const auto sounds = session.Events().TakeSounds();
            Check(sounds.size() == 1 && sounds[0].name == "pop" &&
                      sounds[0].kind == perlin::session::SoundRequest::Kind::Named,
                  "pickup by another collector pops");
            Check(sounds.size() == 1 && sounds[0].x == 1.0f && sounds[0].y == 2.0f && sounds[0].z == 3.0f,
                  "pickup pop plays at the item");
            perlin::proto::RemoveEntityPacket remove;
            remove.entityIdSelf = 70;
            Inject(session, remove);
            perlin::entity::Entity item;
            Check(session.Entities().Find(7, item), "a collected item outlives its removal while it flies");
        }
        {
            bedrock::GameSession session;
            session.BeginReplayMode("local", 7, perlin::kBedrockProtocol);
            session.Movement().SetPose(1, 64, 3, 20, -5);
            perlin::proto::MovePlayerPacket head;
            head.runtimeId = 7;
            head.mode = perlin::proto::MovePlayerPacketMode::Rotation;
            head.position = {200000, 20000, -200000};
            head.yaw = 120;
            head.pitch = 10;
            head.headYaw = 90;
            head.onGround = true;
            Inject(session, head);
            auto pose = session.Movement().Pose();
            Check(pose.x == 1 && pose.y == 64 && pose.z == 3 && pose.yaw == 20,
                  "OnlyHeadRot does not replace local position or body yaw");
            Check(pose.pitch == 10 && pose.headYaw == 90 && pose.onGround,
                  "OnlyHeadRot applies local head rotation and ground state");
            perlin::session::ServerMotion motion;
            Check(session.Movement().TakeServerMotion(motion) && motion.hasRotation && motion.yaw == 20 &&
                      motion.pitch == 10 && !motion.poseChanged && !motion.teleport && !motion.hasVelocity,
                  "OnlyHeadRot updates local pitch without changing body yaw, position, or velocity");
            Check(!session.Movement().TakeServerMotion(motion), "OnlyHeadRot queues one rotation update");

            head.pitch = std::numeric_limits<float>::quiet_NaN();
            Inject(session, head);
            Check(session.Movement().Pose().pitch == 10 && !session.Movement().TakeServerMotion(motion),
                  "invalid local rotation leaves pose and motion queue unchanged");

            head.pitch = 15;
            head.mode = perlin::proto::MovePlayerPacketMode::Teleport;
            Inject(session, head);
            Check(session.Movement().Pose().x == 1 && !session.Movement().TakeServerMotion(motion),
                  "teleport mode without teleport data leaves the player unchanged");
            head.teleport = perlin::proto::MovePlayerPacketTeleport{};
            head.tick = 42;
            Inject(session, head);
            pose = session.Movement().Pose();
            Check(pose.x == 200000 && pose.z == -200000 && pose.yaw == 120 && pose.pitch == 15,
                  "teleport applies valid distant position and full rotation");
            Check(session.Movement().TakeServerMotion(motion) && motion.poseChanged && motion.teleport &&
                      motion.filterTravel && motion.hasVelocity && motion.tick == 42,
                  "teleport still queues its existing simulation reset");
            head.position.x = movement::kPositionLimit;
            Inject(session, head);
            Check(session.Movement().Pose().x == 200000 && !session.Movement().TakeServerMotion(motion),
                  "out-of-range teleport cannot change pose or queue motion");
            session.Movement().SetPose(-200000, 20000, 200000, 30, 5);
            Check(session.Movement().Pose().x == -200000 && session.Movement().Pose().y == 20000,
                  "local pose synchronization accepts valid distant coordinates");
            session.Movement().SetPose(movement::kPositionLimit, 64, 0, 30, 5);
            Check(session.Movement().Pose().x == -200000, "out-of-range local pose is rejected");
        }
        {
            bedrock::GameSession session;
            session.BeginReplayMode("local", 7, perlin::kBedrockProtocol);
            perlin::proto::MovePlayerPacket head;
            head.runtimeId = 7;
            head.mode = perlin::proto::MovePlayerPacketMode::Rotation;
            Inject(session, head);
            Check(!session.Movement().Pose().known,
                  "head rotation cannot manufacture an initial spawn position");
            session.Entities().AddPlayer(8, 80, "remote", "Remote", {5, 64, -7}, 0, 25, 25, 0, "");
            head.runtimeId = 8;
            head.position = {999, 500, 999};
            head.pitch = 15;
            head.yaw = 150;
            head.headYaw = 65;
            Inject(session, head);
            perlin::entity::Entity remote;
            Check(session.Entities().Find(8, remote) && remote.pos.x == 5 && remote.pos.y == 64 &&
                      remote.pos.z == -7 && remote.yaw == 25,
                  "OnlyHeadRot does not move a remote player or replace its body yaw");
            Check(remote.pitch == 15 && remote.headYaw == 65,
                  "OnlyHeadRot updates remote pitch and head yaw");
        }
        {
            bedrock::GameSession session;
            session.BeginReplayMode("local", 7, perlin::kBedrockProtocol);
            session.Movement().SetPose(1, 64, 3, 0, 0);
            perlin::proto::CorrectPlayerMovePredictionPacket correction;
            correction.predictionType =
                perlin::proto::CorrectPlayerMovePredictionPacketPredictionType::Player;
            correction.position = {4, 65.62001f, 6};
            correction.delta = {0.1f, std::numeric_limits<float>::quiet_NaN(), 0};
            correction.tick = 12;
            Inject(session, correction);
            perlin::session::ServerMotion motion;
            Check(session.Movement().Pose().x == 1 && session.Movement().CorrectionCount() == 0 &&
                      !session.Movement().TakeServerMotion(motion),
                  "non-finite correction velocity cannot poison local prediction state");
            correction.delta.y = -0.0784f;
            Inject(session, correction);
            Check(session.Movement().Pose().x == 4 && session.Movement().CorrectionCount() == 1 &&
                      session.Movement().TakeServerMotion(motion) && motion.correction && motion.tick == 12 &&
                      motion.velocity[1] == -0.0784f,
                  "finite player correction still updates pose and queues velocity replay");

            correction.predictionType =
                perlin::proto::CorrectPlayerMovePredictionPacketPredictionType::Vehicle;
            correction.rotation = {0, 90};
            correction.angularVelocity = std::numeric_limits<float>::infinity();
            Inject(session, correction);
            perlin::session::VehicleCorrection vehicle;
            Check(!session.Movement().TakeVehicleCorrection(vehicle),
                  "non-finite vehicle angular velocity is rejected");
            correction.angularVelocity = 0.25f;
            Inject(session, correction);
            Check(session.Movement().TakeVehicleCorrection(vehicle) && vehicle.tick == 12 &&
                      vehicle.rotation[1] == 90 && vehicle.angularVelocity == 0.25f,
                  "finite vehicle correction still reaches vehicle prediction");

            perlin::proto::SetEntityMotionPacket knockback;
            knockback.runtimeEntityId = 7;
            knockback.velocity = {std::numeric_limits<float>::infinity(), 0.4f, 0};
            knockback.tick = 13;
            Inject(session, knockback);
            Check(!session.Movement().TakeServerMotion(motion), "non-finite local entity motion is rejected");
            knockback.velocity.x = 0.2f;
            Inject(session, knockback);
            Check(session.Movement().TakeServerMotion(motion) && motion.stampedVelocity &&
                      motion.tick == 13 && motion.velocity[0] == 0.2f && motion.velocity[1] == 0.4f,
                  "finite knockback retains its tick and velocity");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Store(119, C::Offhand, 0, 3, 91);
            rig.Respond(C::Armor, 4, 0, 0);
            rig.Respond(C::Hotbar, perlin::inventory::kOffhand, 0, 0);
            Check(rig.session.Carried().inventory.offhand.count == 3,
                  "out-of-range armor and hotbar responses cannot clear the offhand slot");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Open(proto::WindowType::Container);
            rig.Store(1, C::Container, 0, 12, 50);
            rig.Store(1, C::Cursor, 0, 2, 51);
            rig.Store(1, C::Hotbar, 0, 3, 52);
            const auto view = rig.session.Carried().inventory;
            Check(view.chest[0].count == 12 && view.cursor.count == 2 && view.hotbar[0].count == 3,
                  "explicit cursor and player inventory updates cannot replace chest contents");
        }
        {
            InventoryRig rig;
            json::Value nbt;
            std::string error;
            Check(json::Value::Parse(R"({"id":"Chest","CustomName":"§bMenu"})", nbt, error),
                  "parse named chest");
            rig.session.BlockEntities().Set(3, 70, -5, nbt);
            rig.Store(1, proto::ContainerSlotType::Container, 0, 7, 42);
            proto::ContainerOpenPacket open;
            open.windowId = static_cast<proto::WindowID>(1);
            open.windowType = proto::WindowType::Container;
            open.coordinates = {3, 70, -5};
            open.runtimeEntityId = -1;
            Inject(rig.session, open);
            const auto view = rig.session.Carried().inventory;
            Check(view.chestSlots == 27 && view.chest[0].count == 7,
                  "a slot arriving before open does not shrink the chest");
            Check(view.chestCustomName == "§bMenu" && view.chestTitle == "container.chest",
                  "block container keeps its custom title separate from the screen type");
            rig.Open(proto::WindowType::Container);
            Check(rig.session.Carried().inventory.chestCustomName.empty(),
                  "next chest uses its default title");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Open(proto::WindowType::Container);
            rig.Store(1, C::Container, 1, 7, 42);
            rig.Store(0, C::HotbarAndInventory, 1, 4, 43);
            rig.session.Inventory().DropSlot(inventory::kChest0 + 1, true);
            Check(rig.requests.size() == 1 && rig.requests.front().actions.size() == 1,
                  "one menu drop produces a single action");
            if (!rig.requests.empty() && !rig.requests.front().actions.empty()) {
                const auto& action = rig.requests.front().actions.front();
                Check(action.typeId == proto::ItemStackRequestActionsEntryTypeId::Drop &&
                          action.source.slotType.containerId == C::Container && action.source.slot == 1 &&
                          action.source.stackId == 42 && action.count == 7,
                      "menu drop uses the selected chest stack, not the matching hotbar slot");
            }
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            proto::VirtualContainerOpenPacket packet;
            packet.windowId = static_cast<decltype(packet.windowId)>(2);
            packet.sessionId = 42;
            packet.title = "Virtual menu";
            packet.content.resize(9);
            Inject(rig.session, packet);
            rig.Store(2, C::VirtualContainer, 0, 7, 88);
            const auto view = rig.session.Carried().inventory;
            Check(view.chestOpen && view.chestFitRows && view.chestSlots == 9 && view.chest[0].count == 7,
                  "a virtual container retains its own size and contents");
            rig.session.Inventory().ClickSlot(perlin::inventory::kChest0, false);
            Check(rig.requests.size() == 1 && rig.requests[0].actions.size() == 1 &&
                      rig.requests[0].actions[0].source.slotType.containerId == C::VirtualContainer &&
                      rig.requests[0].actions[0].source.stackId == 88 &&
                      rig.requests[0].actions[0].destination.slotType.containerId == C::Cursor,
                  "virtual-container pickup uses its own wire container and stack ID");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            proto::VirtualContainerOpenPacket packet;
            packet.windowId = 2;
            packet.sessionId = 43;
            packet.title = "Virtual shop";
            packet.content.resize(550);
            Inject(rig.session, packet);
            rig.Store(2, C::VirtualContainer, 0, 3, 87);
            rig.Store(2, C::VirtualContainer, 55, 7, 88);
            rig.Store(2, C::VirtualContainer, 548, 2, 89);
            const auto view = rig.session.Carried().inventory;
            Check(view.virtualContainer && view.chestSlots == 550 && view.chest[0].count == 3 &&
                      view.chest[55].count == 7 && view.chest[548].count == 2,
                  "a virtual menu keeps item data from sparse cells beyond the vanilla chest");
            rig.session.Inventory().AutoPlaceOne(perlin::inventory::kChest0 + 548);
            Check(rig.requests.empty(), "a large slot cannot wrap into the byte-sized request slot");
            rig.session.Inventory().AutoPlaceOne(perlin::inventory::kChest0 + 55);
            Check(rig.requests.size() == 1 && rig.requests[0].actions.size() == 1 &&
                      rig.requests[0].actions[0].source.slot == 55 && rig.requests[0].actions[0].count == 1,
                  "an authored buy button auto-places one item from its real slot");

            rig.session.BeginReplayMode("inventory reset", 7, kBedrockProtocol);
            const auto reset = rig.session.Carried().inventory;
            Check(!reset.chestOpen && !reset.virtualContainer && reset.chestSlots == 0 &&
                      reset.chest.size() == inventory::kChestCount &&
                      std::ranges::all_of(reset.chest, &session::ItemStackInfo::Empty),
                  "a session reset closes the virtual menu and clears the allocated chest slots");
        }
        for (const auto type :
             {proto::WindowType::Furnace, proto::WindowType::BlastFurnace, proto::WindowType::Smoker}) {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Store(1, C::Container, 2, 5, 23);
            rig.Store(1, C::Container, 8, 8, 24);
            rig.Open(type);
            const auto initial = rig.session.Carried().inventory;
            Check(initial.chestSlots == 3 && initial.chest[2].count == 5,
                  "early furnace contents respect the three-slot window");
            for (int slot = 0; slot < 3; ++slot)
                rig.Store(1, C::Container, slot, 4, 10 + slot);
            const C ingredient = type == proto::WindowType::BlastFurnace ? C::BlastFurnaceIngredient
                                 : type == proto::WindowType::Smoker     ? C::SmokerIngredient
                                                                         : C::FurnaceIngredient;
            rig.Respond(ingredient, 0, 1, 100);
            rig.Respond(C::FurnaceFuel, 1, 2, 101);
            rig.Respond(C::FurnaceOutput, 2, 3, 102);
            const auto view = rig.session.Carried().inventory;
            Check(view.chest[0].count == 1 && view.chest[1].count == 2 && view.chest[2].count == 3,
                  "furnace ingredient, fuel and output responses update their own slots");
            rig.session.Inventory().ClickSlot(perlin::inventory::kChest0, false);
            Check(rig.requests.size() == 1 && rig.requests[0].actions.size() == 1 &&
                      rig.requests[0].actions[0].source.slotType.containerId == ingredient &&
                      rig.requests[0].actions[0].source.stackId == 100,
                  "the next furnace action uses the server-confirmed stack ID");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Open(proto::WindowType::Horse);
            rig.Store(1, C::HorseEquip, 0, 1, 31);
            rig.Store(1, C::Container, 0, 4, 32);
            rig.Respond(C::HorseEquip, 0, 1, 71);
            rig.Respond(C::Container, 0, 3, 72);
            const auto view = rig.session.Carried().inventory;
            Check(view.horse[0].count == 1 && view.horse[2].count == 3,
                  "horse equipment and horse chest responses reach separate local slots");
            rig.session.Inventory().ClickSlot(perlin::inventory::kHorse0, false);
            Check(rig.requests.size() == 1 && rig.requests[0].actions.size() == 1 &&
                      rig.requests[0].actions[0].source.stackId == 71,
                  "the next horse action uses the server-confirmed stack ID");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Open(proto::WindowType::Horse);
            rig.Store(1, C::HorseEquip, 0, 1, 51);
            rig.session.Inventory().ClickSlot(perlin::inventory::kHorse0, false);
            Check(rig.requests.size() == 1 && rig.session.Carried().inventory.horse[0].Empty(),
                  "taking horse equipment creates an optimistic request");
            if (!rig.requests.empty()) {
                proto::ItemStackResponsePacket reject;
                proto::ItemStackResponsesEntry response;
                response.status = proto::ItemStackResponsesEntryStatus::Error;
                response.requestId = rig.requests[0].requestId;
                reject.responses.push_back(response);
                Inject(rig.session, reject);
                Check(rig.session.Carried().inventory.horse[0].count == 1 &&
                          rig.session.Carried().inventory.cursor.Empty(),
                      "a rejected horse request restores the visible inventory");
                rig.session.Inventory().ClickSlot(perlin::inventory::kHorse0, false);
                Check(rig.requests.size() == 2 && rig.requests[1].actions.size() == 1 &&
                          rig.requests[1].actions[0].source.stackId == 51,
                      "a rejected horse request restores the raw item and stack ID for the next request");
            }
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            rig.Store(0, C::HotbarAndInventory, 0, 1, 81);
            rig.session.Carried().offhandParity = true;
            rig.session.Inventory().SwapOffhand();
            Check(rig.session.Carried().inventory.offhand.count == 1 && rig.requests.size() == 1 &&
                      rig.requests[0].actions.size() == 1 &&
                      rig.requests[0].actions[0].typeId == proto::ItemStackRequestActionsEntryTypeId::Swap &&
                      rig.requests[0].actions[0].destination.slotType.containerId == C::Offhand,
                  "offhand swap uses an inventory transaction even when preview offhand is enabled");
        }
        {
            bedrock::GameSession session;
            proto::StartGamePacket start;
            start.dayCycleStopTime = 1727838;
            start.currentTick = 0;
            Inject(session, start);
            double ticks = 0;
            Check(session.World().GetTicks(ticks) && ticks >= 1727838 && ticks < 1727938,
                  "StartGame seeds daylight even when the simulation tick is zero");
            proto::SetTimePacket time;
            time.time = 18000;
            Inject(session, time);
            Check(session.World().GetTicks(ticks) && ticks >= 18000 && ticks < 18100,
                  "SetTime replaces the initial daylight estimate");
        }
        {
            using C = proto::ContainerSlotType;
            InventoryRig rig;
            proto::StartGamePacket start;
            start.runtimeEntityId = 7;
            start.entityId = 71;
            start.serverAuthoritativeInventory = true;
            start.rewindHistorySize = 40;
            start.experiments.push_back({"offhand_parity", true});
            Inject(rig.session, start);
            Check(rig.session.Movement().rewindHistorySize == 40,
                  "StartGame sets the movement rewind window");
            Check(rig.session.Carried().offhandParity,
                  "StartGame negotiates offhand parity without a brand check");
            rig.Store(119, C::Offhand, 0, 7, 91);
            rig.session.Inventory().DropSlot(inventory::kOffhand, false);
            Check(rig.session.Carried().inventory.offhand.count == 6 && rig.requests.size() == 1 &&
                      rig.requests[0].actions.size() == 1 && rig.requests[0].actions[0].count == 1 &&
                      rig.requests[0].actions[0].source.slotType.containerId == C::Offhand,
                  "Q drops one item from the offhand using its actual container and stack ID");
            if (!rig.requests.empty()) {
                proto::ItemStackResponsePacket reject;
                proto::ItemStackResponsesEntry response;
                response.status = proto::ItemStackResponsesEntryStatus::Error;
                response.requestId = rig.requests[0].requestId;
                reject.responses.push_back(response);
                Inject(rig.session, reject);
                Check(rig.session.Carried().inventory.offhand.count == 7,
                      "a rejected offhand drop restores the stack");
                rig.session.Inventory().DropSlot(inventory::kOffhand, true);
                Check(rig.requests.size() == 2 && !rig.requests.back().actions.empty() &&
                          rig.requests.back().actions[0].count == 7 &&
                          rig.session.Carried().inventory.offhand.Empty(),
                      "Ctrl+Q drops the full offhand stack");
            }
        }
        {
            bedrock::GameSession session;
            session.BeginReplayMode("cooldown", 7, kBedrockProtocol);
            std::vector<proto::TransactionUseItem> attempts;
            int cooldownEchoes = 0;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& bytes) {
                if (id == proto::ClientStartItemCooldownPacket::kId)
                    ++cooldownEchoes;
                if (id != proto::InventoryTransactionPacket::kId)
                    return;
                proto::InventoryTransactionPacket packet;
                net::ReadStream stream(bytes.data(), bytes.size());
                Check(proto::Read(stream, packet) && stream.remaining() == 0,
                      "cooldown transaction encodes fully");
                if (const auto* use =
                        std::get_if<proto::TransactionUseItem>(&packet.transaction.transactionData))
                    attempts.push_back(*use);
            });
            proto::ItemRegistryPacket registry;
            proto::ItemstatesEntry horn;
            horn.name = "minecraft:goat_horn";
            horn.runtimeId = 21;
            horn.nbt = CooldownItem("unused", 0, "test:incorrect_override").nbt;
            registry.itemstates.push_back(horn);
            registry.itemstates.push_back(CooldownItem("test:first", 22, "test:shared"));
            registry.itemstates.push_back(CooldownItem("test:second", 23, "test:shared"));
            registry.itemstates.push_back(CooldownItem("test:attack", 24, "test:shared", "attack"));
            registry.itemstates.push_back(CooldownItem("minecraft:apple", 25, "food"));
            Inject(session, registry);

            Inject(session, proto::ClientStartItemCooldownPacket{"goat_horn", 3});
            Check(session.Cooldowns().Ticks("minecraft:goat_horn") == 3 &&
                      session.Cooldowns().UseOnCooldown("minecraft:goat_horn"),
                  "a native item getter's cooldown category takes precedence over component metadata");
            Inject(session, proto::ClientStartItemCooldownPacket{"minecraft:goat_horn", 1});
            Check(session.Cooldowns().Ticks("minecraft:goat_horn") == 1,
                  "qualified and unqualified categories replace the same cooldown");
            session.Cooldowns().running.Tick();
            Check(!session.Cooldowns().UseOnCooldown("minecraft:goat_horn"),
                  "cooldown expires after its simulation tick");
            Inject(session, proto::ClientStartItemCooldownPacket{"food", 2});
            Check(session.Cooldowns().UseOnCooldown("minecraft:apple"),
                  "component cooldown metadata is read for vanilla item registry entries too");
            Inject(session, proto::ClientStartItemCooldownPacket{"test:shared", 2});
            Check(session.Cooldowns().UseOnCooldown("test:first") &&
                      session.Cooldowns().UseOnCooldown("test:second") &&
                      !session.Cooldowns().UseOnCooldown("test:attack") &&
                      session.Cooldowns().Ticks("test:attack") == 2,
                  "shared categories affect all members while use and attack actions stay distinct");
            session.InjectIncoming(proto::ClientStartItemCooldownPacket::kId, {0x04, 't'});
            Check(session.Cooldowns().Ticks("test:first") == 2,
                  "a truncated cooldown cannot reset valid state");
            Check(cooldownEchoes == 0, "received cooldowns are not echoed back to the server");

            proto::InventorySlotPacket held;
            held.windowId = proto::WindowIDVarint::Inventory;
            held.slot = 0;
            held.item.networkId = 22;
            held.item.count = 2;
            held.item.hasStackId = true;
            held.item.stackId = 9;
            Inject(session, held);
            Check(session.HeldItemUseOnCooldown(),
                  "the selected main-hand item resolves its cooldown by network ID");
            proto::InventorySlotPacket offhand = held;
            offhand.windowId = proto::WindowIDVarint::Offhand;
            offhand.item.networkId = 21;
            Inject(session, offhand);
            session.Carried().useOffhand = true;
            Check(!session.HeldItemUseOnCooldown(),
                  "the off-hand query does not reuse the main-hand cooldown");
            session.Carried().useOffhand = false;
            const float eye[3] = {0, 2, 0};
            Check(session.Actions().SendUseItemInAir(eye, true),
                  "an air-use attempt is sent while the item is on cooldown");
            Check(attempts.size() == 1 &&
                      attempts.back().actionType == proto::TransactionUseItemActionType::ClickAir &&
                      attempts.back().clientCooldownState ==
                          proto::TransactionUseItemClientCooldownState::Off &&
                      attempts.back().clientPrediction == proto::TransactionUseItemClientPrediction::Failure,
                  "ordinary air attempts preserve the matched client's cooldown and prediction wire states");
            Check(session.Carried().inventory.hotbar[0].count == 2,
                  "a blocked air use does not consume inventory");
            held.item.blockRuntimeId = 1;
            Inject(session, held);
            session.NetLevel().EnsureChunk(0, 0);
            const int destination[3] = {0, 0, 0};
            const float click[3] = {0.5f, 0.5f, 0.5f};
            Check(!session.Actions().SendUseItemOnBlock(0, 0, 0, 1, click, eye, 2, destination),
                  "a cooling-down held block does not produce a successful placement prediction");
            Check(attempts.size() == 2 &&
                      attempts.back().actionType == proto::TransactionUseItemActionType::ClickBlock &&
                      attempts.back().clientCooldownState ==
                          proto::TransactionUseItemClientCooldownState::Off &&
                      attempts.back().clientPrediction ==
                          proto::TransactionUseItemClientPrediction::Failure &&
                      session.Carried().inventory.hotbar[0].count == 2,
                  "blocked placement still sends the failure transaction without consuming its item");
            Check(session.Actions().SendUseItemOnBlock(0, 0, 0, 1, click, eye, 1, destination) &&
                      attempts.size() == 3 &&
                      attempts.back().clientPrediction == proto::TransactionUseItemClientPrediction::Success,
                  "a held-item cooldown does not block the block's own interaction");
            session.Cooldowns().running.Tick();
            Check(session.Cooldowns().Ticks("test:first") == 1, "one tick leaves one cooldown tick");
            session.Cooldowns().running.Tick();
            Check(!session.Cooldowns().UseOnCooldown("test:first") &&
                      !session.Cooldowns().UseOnCooldown("test:second"),
                  "all members of a category become usable when the cooldown expires");
            Check(session.Actions().SendUseItemOnBlock(0, 0, 0, 1, click, eye, 2, destination) &&
                      attempts.size() == 4 &&
                      attempts.back().clientPrediction ==
                          proto::TransactionUseItemClientPrediction::Success &&
                      session.Carried().inventory.hotbar[0].count == 1,
                  "placement resumes and consumes one item after the server cooldown expires");
            Inject(session, proto::ClientStartItemCooldownPacket{"test:shared", 5});
            proto::ItemRegistryPacket replacement;
            replacement.itemstates.push_back(CooldownItem("test:first", 22, "test:changed"));
            Inject(session, replacement);
            Check(!session.Cooldowns().UseOnCooldown("test:first") &&
                      session.Cooldowns().UseOnCooldown("test:second"),
                  "a later registry updates the items it lists and keeps the others' categories");
            Inject(session, registry);
            Check(session.Cooldowns().Ticks("test:first") == 5,
                  "registry replacement preserves the player's active category durations");
            Inject(session, proto::ItemRegistryPacket{});
            Check(session.Cooldowns().Ticks("test:first") == 5,
                  "an ignored empty registry does not discard cooldown definitions");
            session.Observers().SetSentTap({});
        }
        {
            // Some networks resend only their custom items after the player spawns.
            bedrock::GameSession session;
            session.BeginReplayMode("partial-registry", 7, kBedrockProtocol);
            proto::ItemRegistryPacket full;
            proto::ItemstatesEntry entry;
            entry.name = "minecraft:stone_sword";
            entry.runtimeId = 31;
            full.itemstates.push_back(entry);
            full.itemstates.push_back(CooldownItem("test:knockback_stick", 900, "test:stick"));
            Inject(session, full);
            proto::ItemRegistryPacket customOnly;
            customOnly.itemstates.push_back(CooldownItem("test:knockback_stick", 900, "test:stick"));
            Inject(session, customOnly);
            proto::InventorySlotPacket sword;
            sword.windowId = proto::WindowIDVarint::Inventory;
            sword.slot = 0;
            sword.item.networkId = 31;
            sword.item.count = 1;
            sword.item.hasStackId = true;
            sword.item.stackId = 3;
            Inject(session, sword);
            Check(session.Carried().inventory.hotbar[0].name == "minecraft:stone_sword",
                  "a registry listing only custom items keeps the vanilla items from the first one");
        }
        if (failures == 0)
            std::puts("handler_dispatch_test: ok");
        return failures == 0 ? 0 : 1;
    }
}
