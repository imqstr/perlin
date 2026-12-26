#include "InteractionFixture.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "ItemFixtures.hpp"
#include "MovementProtocolFixtures.hpp"
#include "client/systems/player/AmmoRules.hpp"
#include "network/Stream.hpp"
#include "network/Transport.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>
#include <variant>

namespace {
    using namespace perlin;

    proto::ItemV4 EnchantedUseItem(int16_t id, int16_t enchant, int16_t level) {
        proto::ItemV4 item;
        item.networkId = id;
        item.count = 1;
        proto::ItemExtraDataWithoutBlockingTick extra;
        extra.hasNbt = proto::ItemExtraDataWithoutBlockingTickHasNbt::True;
        extra.nbt.emplace();
        extra.nbt->version = 1;
        extra.nbt->nbt.bytes = {10,
                                0,
                                0,
                                9,
                                4,
                                0,
                                'e',
                                'n',
                                'c',
                                'h',
                                10,
                                1,
                                0,
                                0,
                                0,
                                2,
                                2,
                                0,
                                'i',
                                'd',
                                static_cast<uint8_t>(enchant),
                                static_cast<uint8_t>(enchant >> 8),
                                2,
                                3,
                                0,
                                'l',
                                'v',
                                'l',
                                static_cast<uint8_t>(level),
                                static_cast<uint8_t>(level >> 8),
                                0,
                                0};
        item.extra = std::move(extra);
        return item;
    }

    proto::ItemstatesEntry CustomUseItem(bool useModifiers, std::optional<float> movementModifier) {
        proto::ItemstatesEntry item;
        item.name = "test:timed_use";
        item.runtimeId = 90;
        item.componentBased = true;
        item.version = proto::ItemstatesEntryVersion::DataDriven;
        net::WriteStream stream(item.nbt.bytes);
        const auto byte = [&](uint8_t value) {
            stream.u8(value);
        };
        const auto text = [&](std::string value) {
            uint32_t length = static_cast<uint32_t>(value.size());
            stream.varint(length);
            stream.chars(value, value.size());
        };
        byte(10);
        text("");
        if (useModifiers) {
            byte(10);
            text("minecraft:use_modifiers");
            byte(5);
            text("use_duration");
            float duration = 2.0f;
            stream.le(duration);
            if (movementModifier) {
                byte(5);
                text("movement_modifier");
                stream.le(*movementModifier);
            }
            byte(0);
        } else {
            byte(3);
            text("use_duration");
            int32_t duration = 40;
            stream.zigzag(duration);
        }
        byte(0);
        return item;
    }

    proto::ItemV4 ChargedCrossbow() {
        auto item = EnchantedUseItem(10, 0, 0);
        auto& bytes = std::get<proto::ItemExtraDataWithoutBlockingTick>(item.extra).nbt->nbt.bytes;
        const std::string name = "minecraft:arrow";
        bytes = {10,  0,   0,   10,  11,
                 0,   'c', 'h', 'a', 'r',
                 'g', 'e', 'd', 'I', 't',
                 'e', 'm', 8,   4,   0,
                 'N', 'a', 'm', 'e', static_cast<uint8_t>(name.size()),
                 0};
        bytes.insert(bytes.end(), name.begin(), name.end());
        bytes.insert(bytes.end(), {1, 5, 0, 'C', 'o', 'u', 'n', 't', 1, 0, 0});
        return item;
    }

    struct UseRig : test::InteractionRig {
        static constexpr int16_t kBrushRuntimeId = 24;
        static constexpr int16_t kGoatHornRuntimeId = 25;
        bedrock::GameSession session;
        struct Air final : physics::World {
            physics::BlockShape Query(int, int, int) const override {
                return {};
            }
        } air;
        int spearAttacks = 0, swings = 0;
        bool attackOnCooldown = false;
        int attempts = 0, releases = 0, starts = 0, entityUses = 0;
        int blockAttempts = 0, blockStarts = 0, blockStops = 0;
        std::optional<proto::PlayerAuthInputPacket> lastMovement;
        std::chrono::steady_clock::time_point now{};
        bool decoded = true;

        UseRig() {
            session.BeginReplayMode("item-use-lifecycle", 7, 2193);
            MovementProtocolTestAccess::Initialize(session);
            MovementProtocolTestAccess::SettleColumn(session, 0, 0);
            session.Movement().SetPose(0.5f, 64, 0.5f, 0, 0);
            player.ReplayPlace(0.5, 64, 0.5);
            proto::ItemRegistryPacket registry;
            int16_t id = 10;
            for (const char* name :
                 {"minecraft:crossbow", "minecraft:arrow", "minecraft:trident", "minecraft:apple",
                  "minecraft:stone", "minecraft:ender_pearl", "minecraft:wind_charge", "minecraft:bow",
                  "minecraft:snowball", "minecraft:diamond_pickaxe", "minecraft:netherite_spear"}) {
                proto::ItemstatesEntry item;
                item.name = name;
                item.runtimeId = id++;
                registry.itemstates.push_back(std::move(item));
            }
            proto::ItemstatesEntry brush;
            brush.name = "minecraft:brush";
            brush.runtimeId = kBrushRuntimeId;
            registry.itemstates.push_back(std::move(brush));
            proto::ItemstatesEntry horn;
            horn.name = "minecraft:goat_horn";
            horn.runtimeId = kGoatHornRuntimeId;
            registry.itemstates.push_back(std::move(horn));
            session.InjectIncoming(registry.kId, net::Encode(registry));
            proto::InventorySlotPacket ammo;
            ammo.windowId = proto::WindowIDVarint::Inventory;
            ammo.slot = 9;
            ammo.item.networkId = 11;
            ammo.item.count = 4;
            session.InjectIncoming(ammo.kId, net::Encode(ammo));
            test::ReceiveHunger(session, 10);
            input.SetCaptured(true);
            session.Observers().SetSentTap([this](uint32_t id, const std::vector<uint8_t>& body) {
                net::ReadStream stream(body.data(), body.size());
                if (id == proto::InventoryTransactionPacket::kId) {
                    proto::InventoryTransactionPacket packet;
                    decoded &= proto::Read(stream, packet) && stream.remaining() == 0;
                    if (const auto* use =
                            std::get_if<proto::TransactionUseItem>(&packet.transaction.transactionData)) {
                        if (use->actionType == proto::TransactionUseItemActionType::Attack) {
                            ++spearAttacks;
                            attackOnCooldown =
                                use->clientCooldownState == proto::TransactionUseItemClientCooldownState::On;
                        }
                        attempts += use->actionType == proto::TransactionUseItemActionType::ClickAir;
                        blockAttempts += use->actionType == proto::TransactionUseItemActionType::ClickBlock;
                    }
                    releases +=
                        packet.transaction.transactionType == proto::TransactionTransactionType::ItemRelease;
                    entityUses += packet.transaction.transactionType ==
                                  proto::TransactionTransactionType::ItemUseOnEntity;
                } else if (id == proto::AnimatePacket::kId) {
                    ++swings;
                } else if (id == proto::PlayerAuthInputPacket::kId) {
                    proto::PlayerAuthInputPacket packet;
                    decoded &= proto::Read(stream, packet) && stream.remaining() == 0;
                    starts += std::ranges::find(packet.inputData, proto::InputData::StartUsingItem) !=
                              packet.inputData.end();
                    lastMovement = packet;
                } else if (id == proto::PlayerActionPacket::kId) {
                    proto::PlayerActionPacket packet;
                    decoded &= proto::Read(stream, packet) && stream.remaining() == 0;
                    blockStarts += packet.action == proto::Action::StartItemUseOn;
                    blockStops += packet.action == proto::Action::StopItemUseOn;
                }
            });
        }

        ~UseRig() {
            session.Observers().SetSentTap({});
        }

        void Held(const proto::ItemV4& item, const std::string& name) {
            proto::InventorySlotPacket slot;
            slot.windowId = proto::WindowIDVarint::Inventory;
            slot.slot = static_cast<uint32_t>(player.Equipped().selected);
            slot.item = item;
            session.InjectIncoming(slot.kId, net::Encode(slot));
            auto& held = player.Equipped().hotbar[player.Equipped().selected];
            held.name = name;
            held.count = item.count;
        }

        void AimAtSand() {
            session.NetLevel().EnsureChunk(0, 0);
            session.NetLevel().SetBlock(1, 64, 1, test::G().blockRegistry.Intern("minecraft:sand"));
            auto& aim = interactionPlayer.aimHit;
            aim.kind = AimHit::Kind::Block;
            aim.bx = 1;
            aim.by = 64;
            aim.bz = 1;
            aim.face = 1;
            aim.point = {1.5, 65, 1.5};
        }

        void Frame(bool blockUse = true) {
            inputManager.Poll();
            FrameContext frame;
            frame.live = &session;
            frame.frameStart = now;
            now += std::chrono::milliseconds(50);
            frame.dt = 0.05f;
            interactionPlayer.UpdateEatingAndDrinking(frame, session);
            MovementProtocolTestAccess::Tick(player, session, inputManager, camera, air);
            if (blockUse) {
                interaction::InteractionTestAccess::Hotbar(interactionPlayer, frame);
                interaction::InteractionTestAccess::BlockUse(interactionPlayer, frame, View(false));
            }
        }
    };
}

namespace perlin::test {
    TEST(HeldItemUse, ReselectingTheSlotKeepsTheJab) {
        UseRig r;
        r.Held(EnchantedUseItem(20, 0, 0), "minecraft:netherite_spear");
        r.player.Equipped().hotbar[1].name = "minecraft:mace";
        r.player.Equipped().hotbar[1].count = 1;
        FrameContext frame;
        frame.live = &r.session;
        const auto jab = [&] {
            r.Press(Action::Attack);
            interaction::InteractionTestAccess::BreakTick(r.interactionPlayer, frame,
                                                          r.player.Equipped().hotbar[0]);
            r.Idle();
        };
        const auto select = [&](Action action) {
            r.Press(action);
            interaction::InteractionTestAccess::Hotbar(r.interactionPlayer, frame);
            r.Idle();
        };
        jab();
        select(Action::Hotbar1);
        EXPECT_TRUE(r.handRenderer.SpearJabActive()) << "reselecting the same slot keeps the jab active";
        jab();
        EXPECT_TRUE(r.decoded) << "a running jab animation cannot suppress an attack";
        EXPECT_EQ(r.spearAttacks, 2);
        select(Action::Hotbar2);
        select(Action::Hotbar1);
        jab();
        EXPECT_TRUE(r.decoded) << "a spear jab after a mace swap reaches the server";
        EXPECT_EQ(r.spearAttacks, 3);
    }

    TEST(HeldItemUse, JabCooldownReachesTheServer) {
        UseRig r;
        constexpr auto spear = "minecraft:netherite_spear";
        proto::ItemRegistryPacket registry;
        registry.itemstates.push_back(CooldownItem(spear, 20, "jab", "attack"));
        r.session.InjectIncoming(registry.kId, net::Encode(registry));
        r.Held(EnchantedUseItem(20, 0, 0), spear);
        const proto::ClientStartItemCooldownPacket cooldown{"jab", 10};
        r.session.InjectIncoming(cooldown.kId, net::Encode(cooldown));
        FrameContext frame;
        frame.live = &r.session;
        r.Press(Action::Attack);
        interaction::InteractionTestAccess::BreakTick(r.interactionPlayer, frame,
                                                      r.player.Equipped().hotbar[0]);
        EXPECT_TRUE(r.decoded) << "an attack on cooldown reaches the server with its cooldown state";
        EXPECT_EQ(r.spearAttacks, 1);
        EXPECT_TRUE(r.attackOnCooldown);
        EXPECT_EQ(r.swings, 0) << "a blocked jab plays no local swing and sends no animation";
        EXPECT_FALSE(r.handRenderer.SpearJabActive());
        EXPECT_EQ(r.interactionPlayer.selfSwing, 0);
        r.Idle();
        r.Held(EnchantedUseItem(18, 0, 0), "minecraft:snowball");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        EXPECT_EQ(r.attempts, 0) << "a jab starts the shared air-use delay even on cooldown";
    }

    TEST(HeldItemUse, PickaxeFallsBackToAirUse) {
        UseRig r;
        r.Held(EnchantedUseItem(19, 0, 0), "minecraft:diamond_pickaxe");
        r.AimAtSand();
        const auto press = [&] {
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            r.input.OnMouseUp(Mouse::Right);
            r.Frame();
        };
        press();
        EXPECT_TRUE(r.decoded) << "an unhandled block permits a pickaxe air-use fallback";
        EXPECT_EQ(r.blockAttempts, 1);
        EXPECT_EQ(r.attempts, 1);
        press();
        EXPECT_TRUE(r.decoded) << "a fresh press after 100 ms can try a block but cannot repeat air use";
        EXPECT_EQ(r.blockAttempts, 2);
        EXPECT_EQ(r.attempts, 1);
        press();
        EXPECT_TRUE(r.decoded) << "a blocked fallback does not extend the 200 ms air-use delay";
        EXPECT_EQ(r.blockAttempts, 3);
        EXPECT_EQ(r.attempts, 2);
    }

    TEST(HeldItemUse, GoatHorn) {
        UseRig r;
        proto::ItemV4 horn;
        horn.networkId = UseRig::kGoatHornRuntimeId;
        horn.count = 1;
        r.Held(horn, "minecraft:goat_horn");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        r.Frame();
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "the horn remains raised while the accepted use is held";
        EXPECT_EQ(r.starts, 1);
        EXPECT_EQ(r.attempts, 1);
        r.input.OnMouseUp(Mouse::Right);
        r.Frame();
        EXPECT_FALSE(r.interactionPlayer.ItemInUse()) << "releasing use lowers the horn";

        const proto::ClientStartItemCooldownPacket cooldown{"goat_horn", 20};
        r.session.InjectIncoming(cooldown.kId, net::Encode(cooldown));
        interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        r.Frame();
        EXPECT_TRUE(r.decoded) << "the horn stays down when its use is on cooldown";
        EXPECT_FALSE(r.interactionPlayer.ItemInUse());
        EXPECT_EQ(r.starts, 1);
    }

    TEST(HeldItemUse, Brush) {
        UseRig r;
        r.Held(EnchantedUseItem(UseRig::kBrushRuntimeId, 0, 0), "minecraft:brush");
        r.AimAtSand();
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        EXPECT_TRUE(r.interactionPlayer.ItemInUse()) << "brushing a block starts held use and its slowdown";
        EXPECT_EQ(r.blockStarts, 1);
        EXPECT_EQ(r.blockAttempts, 1);
        EXPECT_EQ(r.attempts, 0);
        EXPECT_TRUE(MovementProtocolTestAccess::ItemSlow(r.player));
        for (int tick = 0; tick < 12; ++tick)
            r.Frame();
        EXPECT_TRUE(r.interactionPlayer.ItemInUse()) << "the brush stays active through repeated strokes";
        EXPECT_EQ(r.blockAttempts, 1);
        EXPECT_EQ(r.starts, 1);
        r.interactionPlayer.aimHit.kind = AimHit::Kind::None;
        r.Frame();
        EXPECT_TRUE(r.decoded) << "losing the target stops brush use until a block is targeted again";
        EXPECT_FALSE(r.interactionPlayer.ItemInUse());
        EXPECT_EQ(r.blockStops, 1);
        EXPECT_EQ(r.releases, 1);
        r.input.OnMouseUp(Mouse::Right);
        r.Frame();
        EXPECT_EQ(r.blockStops, 1) << "releasing after a brush stop sends no duplicate";
        EXPECT_EQ(r.releases, 1);
    }

    TEST(HeldItemUse, BowDrawSlowsTheSprint) {
        for (const bool aimingAtPlayer : {false, true}) {
            UseRig r;
            r.Held(EnchantedUseItem(17, 0, 0), "minecraft:bow");
            if (aimingAtPlayer) {
                r.session.Entities().AddPlayer(8, 8, "", "Target", {0.5, 64, 2.5}, 0, 0, 0, 0, "");
                r.interactionPlayer.aimHit.kind = AimHit::Kind::Entity;
                r.interactionPlayer.aimHit.entity = 8;
            }
            r.input.OnKeyDown(r.options.GetKey(Action::Forward).code);
            r.input.OnKeyDown(r.options.GetKey(Action::Sprint).code);
            r.Frame();
            EXPECT_TRUE(r.player.Sprinting()) << "forward sprint is active before drawing the bow";
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            EXPECT_TRUE(r.interactionPlayer.ItemInUse())
                << "starting a bow draw activates its slowdown immediately";
            EXPECT_TRUE(MovementProtocolTestAccess::ItemSlow(r.player));
            EXPECT_FALSE(r.player.Sprinting()) << "the first draw tick stops sprint and carries the slowdown";
            ASSERT_TRUE(r.lastMovement);
            EXPECT_NEAR(r.lastMovement->moveVector.z, 0.35f * 0.35f, 0.00001f);
            EXPECT_EQ(r.starts, 1) << "the first draw tick announces bow use";
            EXPECT_EQ(r.entityUses, 0) << "drawing the bow sends no entity interaction";

            proto::SetEntityDataPacket update;
            update.runtimeEntityId = 7;
            proto::MetadataDictionaryEntry flags;
            flags.key = proto::MetadataDictionaryEntryKey::Flags;
            flags.type = proto::MetadataDictionaryEntryType::Long;
            flags.value.emplace<1>(0);
            update.metadata.push_back(flags);
            for (int tick = 0; tick < 3; ++tick) {
                r.session.InjectIncoming(update.kId, net::Encode(update));
                r.Frame();
            }
            EXPECT_EQ(r.attempts, 1)
                << "bow draw stays slow through repeated flag snapshots that omit UsingItem";
            EXPECT_TRUE(r.interactionPlayer.ItemInUse());
            EXPECT_TRUE(MovementProtocolTestAccess::ItemSlow(r.player));
            r.input.OnMouseUp(Mouse::Right);
            r.Frame();
            EXPECT_EQ(r.releases, 1) << "releasing the bow ends its movement slowdown";
            EXPECT_FALSE(MovementProtocolTestAccess::ItemSlow(r.player));
            ASSERT_TRUE(r.lastMovement) << "bow release restores ordinary forward input";
            EXPECT_NEAR(r.lastMovement->moveVector.z, 1.0f, 0.00001f);
        }
    }

    TEST(HeldItemUse, SnowballAtAnEntity) {
        for (const bool aimingAtPlayer : {true, false}) {
            UseRig r;
            r.Held(EnchantedUseItem(18, 0, 0), "minecraft:snowball");
            if (aimingAtPlayer)
                r.session.Entities().AddPlayer(8, 8, "", "Target", {0.5, 64, 2.5}, 0, 0, 0, 0, "");
            else
                r.session.Entities().AddEntity(8, 8, "minecraft:bamboo_raft", {0.5, 64, 2.5}, 0, 0, 0, 0, 1,
                                               0, 0, 0);
            r.interactionPlayer.aimHit.kind = AimHit::Kind::Entity;
            r.interactionPlayer.aimHit.entity = 8;
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            if (aimingAtPlayer) {
                EXPECT_EQ(r.attempts, 1)
                    << "throwing a snowball at a player sends only a click-air transaction";
                EXPECT_EQ(r.entityUses, 0);
            } else {
                EXPECT_EQ(r.attempts, 0) << "using a snowball at a raft still interacts with it";
                EXPECT_EQ(r.entityUses, 1);
            }
        }
    }

    TEST(HeldItemUse, GoldenApples) {
        UseRig r;
        proto::ItemRegistryPacket registry;
        proto::ItemstatesEntry definition;
        definition.name = "minecraft:golden_apple";
        definition.runtimeId = 45;
        registry.itemstates.push_back(definition);
        r.session.InjectIncoming(registry.kId, net::Encode(registry));
        proto::ItemV4 apples;
        apples.networkId = 45;
        apples.count = 3;
        r.Held(apples, "minecraft:golden_apple");
        const auto serverFlags = [&](uint64_t actor, bool usingItem) {
            proto::SetEntityDataPacket data;
            data.runtimeEntityId = actor;
            proto::MetadataDictionaryEntry flags;
            flags.key = proto::MetadataDictionaryEntryKey::Flags;
            flags.type = proto::MetadataDictionaryEntryType::Long;
            flags.value.emplace<1>(usingItem ? int64_t{1} << 4 : 0);
            data.metadata.push_back(flags);
            r.session.InjectIncoming(data.kId, net::Encode(data));
        };
        r.input.OnMouseDown(Mouse::Right);
        for (int tick = 0; tick < 40; ++tick)
            r.Frame();
        EXPECT_EQ(r.attempts, 2) << "held golden apple: the second air use starts the next apple";
        EXPECT_TRUE(r.interactionPlayer.ItemInUse());
        EXPECT_GT(r.interactionPlayer.HeldItemUseTicks(), 0)
            << "the second apple starts its own animation clock while use stays held";
        EXPECT_LT(r.interactionPlayer.HeldItemUseTicks(), 10);

        for (int tick = 0; tick < 3; ++tick) {
            serverFlags(7, false);
            r.Frame();
        }
        EXPECT_EQ(r.attempts, 2)
            << "unrelated flag updates with UsingItem already clear preserve local slowdown";
        EXPECT_TRUE(r.interactionPlayer.ItemInUse());
        EXPECT_TRUE(MovementProtocolTestAccess::ItemSlow(r.player));

        serverFlags(7, true);
        r.Frame();
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "a server write that keeps UsingItem set leaves the use running";
        serverFlags(8, false);
        r.Frame();
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "another actor's UsingItem flag cannot stop the local use";

        serverFlags(7, false);
        r.Frame(false);
        EXPECT_FALSE(r.interactionPlayer.ItemInUse())
            << "the server clearing UsingItem stops the local use without a release";
        EXPECT_EQ(r.releases, 0);
        EXPECT_EQ(r.interactionPlayer.HeldItemUseTicks(), -1)
            << "a server stop clears the animation clock before the next bite starts";
        interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
        r.Frame();
        EXPECT_EQ(r.attempts, 3) << "the held button then starts the next apple with a new air use";
        EXPECT_TRUE(r.interactionPlayer.ItemInUse());
        r.input.OnMouseUp(Mouse::Right);
        r.Frame();
        EXPECT_EQ(r.releases, 1) << "letting go releases the use the server is now tracking";
        EXPECT_FALSE(r.interactionPlayer.ItemInUse());

        serverFlags(7, false);
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        EXPECT_EQ(r.attempts, 3) << "releasing food does not bypass the air-use delay on a quick re-press";
        EXPECT_FALSE(r.interactionPlayer.ItemInUse());
        r.input.OnMouseUp(Mouse::Right);
        r.Frame();
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        EXPECT_EQ(r.attempts, 4)
            << "a clear received before a fresh press does not stop the use that press starts";
        EXPECT_TRUE(r.interactionPlayer.ItemInUse());
    }

    TEST(HeldItemUse, CustomUseModifiers) {
        for (const auto& [hasComponent, configured, expected] :
             {std::tuple{false, std::optional<float>{}, 0.35f},
              std::tuple{true, std::optional<float>{}, 1.0f},
              std::tuple{true, std::optional<float>{0.5f}, 0.5f},
              std::tuple{true, std::optional<float>{0.0f}, 0.0f}}) {
            UseRig r;
            proto::ItemRegistryPacket registry;
            registry.itemstates.push_back(CustomUseItem(hasComponent, configured));
            r.session.InjectIncoming(registry.kId, net::Encode(registry));
            CustomItemDef definition;
            EXPECT_TRUE(test::G().serverBlocks.Item("test:timed_use", definition))
                << "received custom use metadata preserves explicit and component-dependent default modifiers";
            EXPECT_EQ(definition.useTicks, 40);
            EXPECT_EQ(definition.useMovementModifier, expected);
            r.Held(EnchantedUseItem(90, 0, 0), "test:timed_use");
            r.input.OnKeyDown(r.options.GetKey(Action::Forward).code);
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            r.Frame(false);
            EXPECT_TRUE(r.decoded)
                << "a received custom timed-use item starts the real held-use movement path";
            EXPECT_EQ(r.attempts, 1);
            EXPECT_EQ(r.starts, 1);
            EXPECT_TRUE(r.interactionPlayer.ItemInUse());
            EXPECT_TRUE(MovementProtocolTestAccess::ItemSlow(r.player));
            ASSERT_TRUE(r.lastMovement)
                << "custom movement modifier reaches the actual auth-input vector and is squared once";
            EXPECT_NEAR(r.lastMovement->moveVector.z, expected * expected, 0.00001f);
            r.input.OnMouseUp(Mouse::Right);
            r.Frame(false);
            EXPECT_EQ(r.releases, 1) << "ending custom held use restores the ordinary movement vector";
            EXPECT_FALSE(MovementProtocolTestAccess::ItemSlow(r.player));
            ASSERT_TRUE(r.lastMovement);
            EXPECT_NEAR(r.lastMovement->moveVector.z, 1.0f, 0.00001f);
        }
    }

    TEST(HeldItemUse, DryRiptide) {
        UseRig r;
        r.Held(EnchantedUseItem(12, 30, 1), "minecraft:trident");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        r.Frame(false);
        EXPECT_TRUE(r.decoded)
            << "dry Riptide sends the air-use attempt without starting held use or a movement start flag";
        EXPECT_EQ(r.attempts, 1);
        EXPECT_EQ(r.starts, 0);
        EXPECT_FALSE(r.interactionPlayer.ItemInUse());
        r.input.OnMouseUp(Mouse::Right);
        r.Frame(false);
        EXPECT_EQ(r.releases, 0) << "a rejected dry Riptide use has no active charge to release";
    }

    TEST(HeldItemUse, QuickCharge) {
        UseRig r;
        r.Held(EnchantedUseItem(10, 35, 3), "minecraft:crossbow");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        for (int tick = 0; tick < 5; ++tick)
            r.Frame(false);
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "Quick Charge III starts one crossbow use and remains active before its duration elapses";
        EXPECT_EQ(r.starts, 1);
        EXPECT_EQ(r.attempts, 1);
        r.Held(EnchantedUseItem(10, 35, 5), "minecraft:crossbow");
        r.Frame(false);
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "an enchantment update does not replace the duration captured for an already active use";
        for (int tick = 0; tick < 10; ++tick)
            r.Frame(false);
        EXPECT_TRUE(r.decoded)
            << "crossbow timer completion stops local use without inventing a release or second transaction";
        EXPECT_FALSE(r.interactionPlayer.ItemInUse());
        EXPECT_EQ(r.releases, 0);
        EXPECT_EQ(r.attempts, 1);
        r.input.OnMouseUp(Mouse::Right);
        r.Frame(false);
        EXPECT_EQ(r.releases, 0)
            << "releasing after timed completion cannot duplicate completion as a release";
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        r.Frame(false);
        r.Frame(false);
        r.Frame(false);
        EXPECT_FALSE(r.interactionPlayer.ItemInUse())
            << "the next use observes updated Quick Charge V and completes its zero-duration use";
        EXPECT_EQ(r.attempts, 2);
        EXPECT_EQ(r.starts, 2);
        r.input.OnMouseUp(Mouse::Right);
        r.Frame(false);
        r.Held(EnchantedUseItem(10, 35, 6), "minecraft:crossbow");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        for (int tick = 0; tick < 15; ++tick)
            r.Frame(false);
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "a negative native Quick Charge duration is retained instead of wrapping or expiring";
        EXPECT_EQ(r.starts, 3);
        r.input.OnMouseUp(Mouse::Right);
        r.Frame(false);
        EXPECT_FALSE(r.interactionPlayer.ItemInUse())
            << "manual release still cancels a retained negative-duration use exactly once";
        EXPECT_EQ(r.releases, 1);
    }

    TEST(HeldItemUse, ComponentItemsRepeat) {
        for (const std::string component : {"minecraft:throwable", "minecraft:legacy_trigger_on_use"}) {
            UseRig r;
            proto::ItemRegistryPacket registry;
            auto custom = CooldownItem("test:repeat", 26, "custom");
            auto& bytes = custom.nbt.bytes;
            bytes.resize(bytes.size() - 2);
            bytes.insert(bytes.end(), {10, static_cast<uint8_t>(component.size())});
            bytes.insert(bytes.end(), component.begin(), component.end());
            bytes.insert(bytes.end(), {0, 0, 0});
            registry.itemstates.push_back(std::move(custom));
            r.session.InjectIncoming(registry.kId, net::Encode(registry));
            r.Held(EnchantedUseItem(26, 0, 0), "test:repeat");
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            r.now = std::chrono::steady_clock::time_point{} + std::chrono::milliseconds(199);
            r.Frame();
            EXPECT_EQ(r.attempts, 1) << "a component item waits for the air-use deadline";
            r.Frame();
            EXPECT_EQ(r.attempts, 2) << "a component item repeats without a hardcoded identifier";
        }
    }

    TEST(HeldItemUse, SnowballInputFollowsTheSlot) {
        UseRig r;
        r.player.Equipped().selected = 1;
        r.Held(EnchantedUseItem(19, 0, 0), "minecraft:diamond_pickaxe");
        r.player.Equipped().selected = 0;
        r.Held(EnchantedUseItem(18, 0, 0), "minecraft:snowball");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        r.input.OnMouseWheel(-1);
        for (int i = 0; i < 10; ++i)
            r.Frame();
        EXPECT_EQ(r.player.Equipped().selected, 1)
            << "the retained snowball input uses the newly selected item once, then stops";
        EXPECT_EQ(r.attempts, 2);
    }

    TEST(HeldItemUse, WindChargeWaitsAfterAPearl) {
        for (bool wheel : {true, false}) {
            UseRig r;
            auto charges = EnchantedUseItem(16, 0, 0);
            charges.count = 3;
            r.player.Equipped().selected = 1;
            r.Held(charges, "minecraft:wind_charge");
            r.player.Equipped().selected = 0;
            auto pearls = EnchantedUseItem(15, 0, 0);
            pearls.count = 3;
            r.Held(pearls, "minecraft:ender_pearl");
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            const int secondSlot = r.options.GetKey(Action::Hotbar2).code;
            if (wheel)
                r.input.OnMouseWheel(-1);
            else
                r.input.OnKeyDown(secondSlot);
            r.Frame();
            if (!wheel)
                r.input.OnKeyUp(secondSlot);
            r.Frame();
            r.Frame();
            EXPECT_EQ(r.player.Equipped().selected, 1)
                << "switching from a pearl to a wind charge respects the air-use delay";
            EXPECT_EQ(r.attempts, 1);
            EXPECT_EQ(r.session.Carried().inventory.hotbar[0].count, 2);
            interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
            r.Frame();
            EXPECT_TRUE(r.decoded)
                << "holding right click throws from the new slot while the pearl is cooling down";
            EXPECT_EQ(r.attempts, 2);
            EXPECT_EQ(r.session.Carried().inventory.hotbar[1].count, 2);
            EXPECT_GT(r.session.Cooldowns().Ticks("minecraft:ender_pearl"), 0);
            EXPECT_EQ(r.session.Cooldowns().Ticks("minecraft:wind_charge"), 10);
            r.input.OnMouseWheel(1);
            r.Frame();
            r.input.OnMouseUp(Mouse::Right);
            interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
            r.Frame();
            EXPECT_EQ(r.player.Equipped().selected, 0)
                << "release cancels a pending hotbar throw without sending an item release";
            EXPECT_EQ(r.attempts, 2);
            EXPECT_EQ(r.releases, 0);
            EXPECT_EQ(r.starts, 0);
        }
    }

    TEST(HeldItemUse, ThrownItemsPredictTheirCooldown) {
        for (const auto& [id, name, duration] : {std::tuple{int16_t{15}, "minecraft:ender_pearl", 20},
                                                 std::tuple{int16_t{16}, "minecraft:wind_charge", 10}}) {
            UseRig r;
            auto stack = EnchantedUseItem(id, 0, 0);
            stack.count = 3;
            r.Held(stack, name);
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            EXPECT_EQ(r.attempts, 1)
                << "a thrown item predicts consumption/cooldown without entering timed use";
            EXPECT_FALSE(r.interactionPlayer.ItemInUse());
            EXPECT_EQ(r.starts, 0);
            EXPECT_EQ(r.session.Carried().inventory.hotbar[0].count, 2);
            EXPECT_EQ(r.session.Cooldowns().Ticks(name), duration);
            EXPECT_EQ(r.swings, 1) << "a throw swings the arm";
            for (int tick = 1; tick < duration; ++tick) {
                interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
                r.Frame();
            }
            EXPECT_EQ(r.swings, 1) << "a throw that the cooldown stops does not";
            EXPECT_EQ(r.session.Carried().inventory.hotbar[0].count, 2)
                << "retained held-throw attempts cannot consume another item while cooldown remains active";
            EXPECT_EQ(r.session.Cooldowns().Ticks(name), 1);
            EXPECT_EQ(r.starts, 0);
            interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
            r.Frame();
            EXPECT_EQ(r.session.Carried().inventory.hotbar[0].count, 1)
                << "continued held use throws again after the locally predicted cooldown expires";
            EXPECT_EQ(r.session.Cooldowns().Ticks(name), duration);
            for (int tick = 0; tick < duration; ++tick) {
                interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
                r.Frame();
            }
            EXPECT_TRUE(r.session.Carried().inventory.hotbar[0].Empty())
                << "last-item throwing empties the stack and does not create a post-use cooldown";
            EXPECT_EQ(r.session.Cooldowns().Ticks(name), 0);
            const int attempts = r.attempts;
            for (int tick = 0; tick < 5; ++tick) {
                interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
                r.Frame();
            }
            EXPECT_EQ(r.attempts, attempts)
                << "an empty thrown stack clears the retained intention without creating a release transaction";
            EXPECT_EQ(r.releases, 0);
        }
    }

    TEST(HeldItemUse, CrossbowCharge) {
        for (bool eventFirst : {false, true}) {
            UseRig r;
            r.Held(EnchantedUseItem(10, 0, 0), "minecraft:crossbow");
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            r.Frame(false);
            EXPECT_EQ(r.attempts, 1) << "an uncharged crossbow starts one active loading use";
            EXPECT_EQ(r.starts, 1);
            EXPECT_TRUE(r.interactionPlayer.ItemInUse());
            proto::EntityEventPacket complete;
            complete.runtimeEntityId = 7;
            complete.eventId = proto::EntityEventPacketEventId::ChargedItem;
            const auto finished = [&] {
                r.session.InjectIncoming(complete.kId, net::Encode(complete));
            };
            if (eventFirst) {
                finished();
                r.Frame(false);
                r.Held(ChargedCrossbow(), "minecraft:crossbow");
            } else {
                r.Held(ChargedCrossbow(), "minecraft:crossbow");
                r.Frame(false);
                finished();
            }
            r.Frame(false);
            EXPECT_TRUE(r.interactionPlayer.ItemInUse())
                << "charge-finish cancels retained input without fabricating a release or cancelling the active timer";
            EXPECT_EQ(r.releases, 0);
            for (int tick = 0; tick < 35; ++tick) {
                interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
                r.Frame();
            }
            EXPECT_TRUE(r.decoded)
                << "charged-item event and NBT in either order prevent same-press crossbow auto-fire after completion";
            EXPECT_EQ(r.attempts, 1);
            EXPECT_EQ(r.starts, 1);
            EXPECT_EQ(r.releases, 0);
            EXPECT_FALSE(r.interactionPlayer.ItemInUse());
            EXPECT_FALSE(r.session.Player().TakeChargedItemUseReset());
            r.input.OnMouseUp(Mouse::Right);
            r.Frame();
            r.input.OnMouseDown(Mouse::Right);
            r.Frame();
            EXPECT_EQ(r.attempts, 2)
                << "a fresh press fires the loaded crossbow without starting another charge";
            EXPECT_EQ(r.starts, 1);
            EXPECT_FALSE(r.interactionPlayer.ItemInUse());
            for (int tick = 0; tick < 8; ++tick) {
                interaction::InteractionTestAccess::ReadyUseRepeat(r.interactionPlayer);
                r.Frame();
            }
            EXPECT_EQ(r.attempts, 2)
                << "the completed charge latch cannot restart loaded firing after physical release and a fresh press";
            EXPECT_EQ(r.releases, 0);
        }
    }

    TEST(HeldItemUse, FoodSurvivesCountChanges) {
        UseRig r;
        auto apple = EnchantedUseItem(13, 0, 0);
        apple.count = 3;
        r.Held(apple, "minecraft:apple");
        r.input.OnMouseDown(Mouse::Right);
        r.Frame();
        apple.count = 2;
        apple.metadata = 7;
        r.Held(apple, "minecraft:apple");
        r.player.Equipped().hotbar[0].aux = 7;
        test::ReceiveHunger(r.session, 20);
        r.Frame(false);
        EXPECT_TRUE(r.interactionPlayer.ItemInUse())
            << "nonempty count, aux and hunger changes preserve active food use and its movement slowdown";
        EXPECT_EQ(r.attempts, 1);
        EXPECT_EQ(r.releases, 0);
        EXPECT_TRUE(MovementProtocolTestAccess::ItemSlow(r.player));
        r.player.Equipped().hotbar[1] = r.player.Equipped().hotbar[0];
        r.Press(static_cast<Action>(static_cast<int>(Action::Hotbar1) + 1));
        FrameContext hotbarFrame;
        hotbarFrame.live = &r.session;
        interaction::InteractionTestAccess::Hotbar(r.interactionPlayer, hotbarFrame);
        EXPECT_FALSE(r.interactionPlayer.ItemInUse())
            << "changing slots cancels the old use locally without releasing a weapon or sending a consume";
        EXPECT_EQ(r.releases, 0);
        EXPECT_EQ(r.player.Equipped().selected, 1);
        EXPECT_FALSE(MovementProtocolTestAccess::ItemSlow(r.player));
        r.Frame(false);
        EXPECT_EQ(r.attempts, 1) << "a held key cannot reuse an old use timer after selection changes";
        EXPECT_EQ(r.releases, 0);
    }

    TEST(HeldItemUse, FailedSendStartsNothing) {
        UseRig r;
        r.Held(EnchantedUseItem(12, 30, 0), "minecraft:trident");
        r.input.OnMouseDown(Mouse::Right);
        MovementProtocolTestAccess::ReplayTransport(r.session, false);
        r.Frame();
        EXPECT_FALSE(r.interactionPlayer.ItemInUse())
            << "a failed air-use send does not start local held use";
        MovementProtocolTestAccess::ReplayTransport(r.session, true);
        r.Frame(false);
        EXPECT_TRUE(r.decoded)
            << "a failed air-use send cannot leak StartUsingItem into a later movement packet";
        EXPECT_EQ(r.starts, 0);
        EXPECT_EQ(r.attempts, 1);
    }
}
