#include "client/features/worldview/BlockOutline.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/selftest/InteractionFixture.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/selftest/ItemFixtures.hpp"
#include "client/selftest/MovementProtocolFixtures.hpp"
#include "client/systems/multiplayer/CustomBlocks.hpp"
#include "client/systems/player/AmmoRules.hpp"
#include "client/systems/player/component/bedrock/interaction/PressAnswered.hpp"
#include "client/systems/player/component/bedrock/interaction/UseClock.hpp"
#include "network/Stream.hpp"
#include "network/Transport.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>
#include <variant>

namespace perlin::interaction {
    void InteractionTestAccess::Hotbar(Player& player, FrameContext& frame) {
        player.UpdateHotbar(frame);
    }

    void InteractionTestAccess::BlockUse(Player& player, FrameContext& frame, const View& view) {
        player.view = view;
        player.ReadButtons(frame);
        player.PassTime(frame.dt);
        player.UpdateBlockUse(frame, false);
    }

    void InteractionTestAccess::BreakTick(Player& player, FrameContext& frame, const ui::HudItem& held,
                                          double elapsed) {
        player.ReadButtons(frame);
        player.PassTime(elapsed);
        player.UpdateBlockBreaking(frame, held, frame.live && frame.live->GameType() == 1);
    }

    bool InteractionTestAccess::CanEat(const Player& player, const GameSession& session,
                                       const std::string& name) {
        return player.CanEat(session, name);
    }

    bool InteractionTestAccess::PressAnswered(Player& player) {
        return player.player.Actor().all_of<interaction::PressAnswered>();
    }

    void InteractionTestAccess::ReadyUseRepeat(Player& player) {
        auto& clock = player.player.Actor().get_or_emplace<UseClock>();
        clock.sinceUse = UseClock::kRepeatSeconds;
        clock.nextAirUse = {};
    }
}
namespace perlin::selftest {
    InteractionRig::InteractionRig()
        : director{audio::AudioDirector::Deps{options,
                                              sounds,
                                              engine,
                                              camera,
                                              player,
                                              selftest::G().blockPalette,
                                              [](const session::SoundRequest&) {},
                                              [] {
                                                  return std::string();
                                              },
                                              [] {
                                                  return std::vector<std::string>{};
                                              },
                                              [] {
                                                  return 0;
                                              },
                                              {}}},
          interactionPlayer{interaction::Player::Deps{
              options, selftest::G().blockPalette, selftest::G().serverBlocks, input, inputManager, camera,
              player, entityRenderer, handRenderer, sounds, director, particles, levelRenderer, weather, rain,
              previousRain,
              [this] {
                  return replaying;
              },
              [this](abi::InteractKind kind, int, int, int, int, uint64_t) {
                  modInteractions.push_back(kind);
                  return modConsumes;
              },
              [this] {
                  vibrations++;
              }}} {}
    interaction::View InteractionRig::View(bool preview) {
        interaction::View v;
        v.previewLevel = &previewLevel;
        v.entities = &entities;
        v.preview = preview;
        return v;
    }

    void InteractionRig::Press(Action action) {
        std::bitset<kActionCount> bits;
        bits.set(static_cast<size_t>(action));
        tick += 2;
        inputManager.SetControlTick(tick);
        inputManager.SetControlActions(bits, tick + 1);
        inputManager.Poll();
    }

    void InteractionRig::Idle() {
        tick += 2;
        inputManager.SetControlTick(tick);
        inputManager.SetControlActions({}, tick);
        inputManager.Poll();
    }

    void InteractionRig::Update(GameSession* live, bool preview) {
        FrameContext f;
        f.live = live;
        interactionPlayer.UpdateGameInput(f, View(preview));
    }
    void ReceiveGameMode(GameSession& session, ui::GameMode mode) {
        const proto::SetPlayerGameTypePacket packet{static_cast<proto::GameMode>(mode)};
        const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
        session.InjectIncoming(packet.kId, net::Encode(packet));
    }

    void ReceiveHunger(GameSession& session, float hunger) {
        proto::PlayerAttributesEntry entry;
        entry.name = "minecraft:player.hunger";
        entry.max = entry.defaultMax = entry.default_ = 20;
        entry.current = hunger;
        proto::UpdateAttributesPacket packet;
        packet.runtimeEntityId = session.Movement().RuntimeId();
        packet.attributes.push_back(std::move(entry));
        const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
        session.InjectIncoming(packet.kId, net::Encode(packet));
    }

    int PlayerInteraction() {
        Checker t("player_interaction_test");

        {
            InteractionRig r;
            const bool shown = r.options.showHud;
            r.Press(Action::ToggleHud);
            r.Update(nullptr);
            t.Check(r.options.showHud != shown, "the hud toggle works even while input is not captured");
        }
        {
            InteractionRig r;
            r.input.SetCaptured(false);
            r.Press(Action::Hotbar1);
            r.interactionPlayer.aimHit.kind = AimHit::Kind::Block;
            r.Update(nullptr, true);
            t.Check(r.interactionPlayer.aimHit.kind == AimHit::Kind::None, "uncaptured input clears the aim");
            t.Equal(r.player.Equipped().selected, 0, "uncaptured input ignores hotbar keys");
            t.Check(!r.interactionPlayer.localCrack.active, "uncaptured input stops local cracking");
        }
        {
            InteractionRig r;
            r.input.SetCaptured(true);
            r.replaying = true;
            r.interactionPlayer.aimHit.kind = AimHit::Kind::Block;
            r.Press(Action::Hotbar1);
            r.Update(nullptr, true);
            t.Check(r.interactionPlayer.aimHit.kind == AimHit::Kind::None,
                    "replay playback suppresses gameplay input");
        }
        {
            InteractionRig r;
            r.input.SetCaptured(true);
            r.Update(nullptr, false);
            t.Equal(r.player.Equipped().selected, 0, "no session and no preview leaves the slot alone");
        }
        {
            InteractionRig r;
            r.input.SetCaptured(true);
            r.Press(Action::Hotbar1);
            r.Press(static_cast<Action>(static_cast<int>(Action::Hotbar1) + 4));
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 4, "pressing hotbar 5 selects slot 4");
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 4, "selection persists without input");
        }
        {
            InteractionRig r;
            r.input.SetCaptured(true);
            r.player.Equipped().selected = 0;
            r.input.OnMouseWheel(1.0f);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 8, "scrolling up from the first slot wraps to the last");
            r.input.OnMouseWheel(-1.0f);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 0, "scrolling down moves to the next slot and wraps");
            r.input.OnMouseWheel(-3.0f);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 3,
                    "several wheel notches in one frame advance several slots");
        }
        {
            InteractionRig r;
            r.input.SetCaptured(true);
            r.input.OnMouseWheel(0.75f);
            r.Idle();
            r.Update(nullptr, true);
            r.options.mouseWheelHotbar = false;
            r.input.OnMouseWheel(-3.0f);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 0, "disabled physical wheel does not select hotbar");
            t.Check(r.inputManager.Scroll() == -3.0f, "menu scroll remains available");
            r.input.OnMouseWheel(-1.0f, false);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 1, "controller and touch wheel still select hotbar");
            r.Press(static_cast<Action>(static_cast<int>(Action::Hotbar1) + 3));
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 3, "number key works with mouse wheel disabled");
            r.options.mouseWheelHotbar = true;
            r.input.OnMouseWheel(-0.5f);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 3, "reenabling does not replay old fractional wheel");
            r.input.OnMouseWheel(-0.5f);
            r.Idle();
            r.Update(nullptr, true);
            t.Equal(r.player.Equipped().selected, 4, "reenabled wheel accumulates new fractional notches");
        }
        {
            InteractionRig r;
            const uint32_t before = r.interactionPlayer.selfSwing;
            r.interactionPlayer.SwingHand();
            t.Equal(r.interactionPlayer.selfSwing, before + 1, "swinging increments the swing counter");
        }
        {
            InteractionRig r;
            r.interactionPlayer.StopBreaking(nullptr);
            t.Check(!r.interactionPlayer.localCrack.active, "stopping with nothing mined is harmless");
            r.interactionPlayer.localCrack.active = true;
            r.interactionPlayer.StopBreaking(nullptr);
            t.Check(!r.interactionPlayer.localCrack.active, "stopping breaking clears the local crack");
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("creative-breaking", 7, kBedrockProtocol);
            MovementProtocolTestAccess::Initialize(session);
            proto::SetPlayerGameTypePacket mode;
            mode.gamemode = static_cast<decltype(mode.gamemode)>(1);
            session.InjectIncoming(mode.kId, net::Encode(mode));
            auto& palette = G().blockPalette;
            const auto hash = BlockPalette::HashState("minecraft:stone", {});
            palette.LearnName(hash, "minecraft:stone");
            session.NetLevel().EnsureChunk(0, 0);
            session.NetLevel().SetBlock(2, 64, 3, palette.Intern(hash));
            int destroys = 0, predictions = 0;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& body) {
                net::ReadStream stream(body.data(), body.size());
                if (id == proto::PlayerActionPacket::kId) {
                    proto::PlayerActionPacket packet;
                    t.Check(proto::Read(stream, packet), "decode creative player action");
                    if (packet.action == proto::Action::CreativePlayerDestroyBlock) {
                        ++destroys;
                        t.Check(packet.runtimeEntityId == 7 && packet.position.x == 2 &&
                                    packet.position.y == 64 && packet.position.z == 3 && packet.face == 1,
                                "creative destroy identifies the player, block and face");
                    }
                } else if (id == proto::PlayerAuthInputPacket::kId) {
                    proto::PlayerAuthInputPacket packet;
                    t.Check(proto::Read(stream, packet), "decode creative movement");
                    if (packet.blockAction)
                        for (const auto& entry : *packet.blockAction) {
                            t.Check(entry.action != proto::Action::CreativePlayerDestroyBlock,
                                    "creative destroy stays out of the movement action list");
                            if (entry.action == proto::Action::PredictBreak)
                                ++predictions;
                        }
                }
            });
            FrameContext frame;
            frame.live = &session;
            auto& aim = r.interactionPlayer.aimHit;
            aim.kind = AimHit::Kind::Block;
            aim.bx = 2;
            aim.by = 64;
            aim.bz = 3;
            aim.face = 1;
            r.Press(Action::Attack);
            interaction::InteractionTestAccess::BreakTick(r.interactionPlayer, frame, {}, 0.05);
            session.Actions().SendMove({});
            session.Observers().SetSentTap({});
            t.Equal(destroys, 1, "creative attack sends one standalone destroy action");
            t.Equal(predictions, 1, "creative attack retains server-authoritative prediction");
        }
        {
            // The packets of the player who recorded a replay move their arm, slot and mined block.
            InteractionRig r;
            r.replaying = true;
            bedrock::GameSession session;
            session.BeginReplayMode("recorded-actions", 7, kBedrockProtocol);
            auto& palette = G().blockPalette;
            const auto hash = BlockPalette::HashState("minecraft:stone", {});
            palette.LearnName(hash, "minecraft:stone");
            const uint16_t stone = palette.Intern(hash);
            session.NetLevel().EnsureChunk(0, 0);
            session.NetLevel().SetBlock(2, 64, 3, stone);
            const auto frame = [&](bool seeking = false) {
                FrameContext f;
                f.live = &session;
                auto view = r.View(false);
                view.seeking = seeking;
                r.interactionPlayer.UpdateGameInput(f, view);
            };
            const auto play = [&](const auto& packet, bool seeking = false) {
                session.InjectClientPacket(packet.kId, net::Encode(packet));
                frame(seeking);
            };
            const auto act = [&](proto::Action action, bool seeking = false) {
                proto::PlayerActionPacket packet;
                packet.runtimeEntityId = 7;
                packet.action = action;
                packet.position = {2, 64, 3};
                packet.face = 1;
                play(packet, seeking);
            };
            proto::AnimatePacket swing;
            swing.actionId = proto::AnimatePacketActionId::SwingArm;
            swing.runtimeEntityId = 7;
            const uint32_t& swings = r.interactionPlayer.selfSwing;
            play(swing, true);
            t.Equal(swings, 0u, "a seek skips the swings on the way");
            play(swing);
            for (int tick = 0; tick < 3; ++tick)
                r.handRenderer.Tick({}, r.options.hand);
            t.Check(swings == 1 && r.handRenderer.SwingProgress(0) > 0.0f, "a recorded swing moves the arm");

            proto::MobEquipmentPacket slot;
            slot.runtimeEntityId = 7;
            slot.slot = slot.selectedSlot = 3;
            play(slot, true);
            t.Equal(session.Carried().inventory.selected, 3,
                    "the held slot follows the recording during a seek");

            const auto& crack = r.interactionPlayer.localCrack;
            act(proto::Action::StartBreak);
            t.Check(!crack.active, "a block is intact when its break starts");
            act(proto::Action::ContinueBreak);
            frame();
            t.Check(crack.active && crack.x == 2 && crack.y == 64 && crack.z == 3 && crack.progress > 0.0f,
                    "a recorded break cracks the block and stays between packets");
            const float progress = crack.progress;
            const uint32_t swung = swings;
            act(proto::Action::ContinueBreak, true);
            t.Check(crack.progress > progress && swings == swung, "a seek only advances the break");
            act(proto::Action::AbortBreak);
            t.Check(!crack.active, "an abandoned break leaves no crack");
            act(proto::Action::StartBreak);
            act(proto::Action::PredictBreak);
            bool loaded = false;
            t.Check(!crack.active && r.interactionPlayer.lastLocalBreak.x == 2 && swings > swung,
                    "a recorded break ends with its effects");
            t.Equal(session.NetLevel().GetBlock(2, 64, 3, loaded), stone,
                    "only the server's packets change the replayed world");
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("held-breaking", 1, kBedrockProtocol);
            auto& palette = G().blockPalette;
            const bool sequential = palette.Sequential();
            const auto customBlock = [](const char* name, float hardness, int32_t blockId = 0) {
                proto::BlockPropertiesEntry entry;
                entry.name = name;
                net::WriteStream stream(entry.state.bytes);
                const auto tag = [&](uint8_t type, std::string key) {
                    stream.u8(type);
                    uint32_t length = static_cast<uint32_t>(key.size());
                    stream.varint(length);
                    stream.chars(key, key.size());
                };
                tag(10, "");
                if (blockId) {
                    tag(10, "vanilla_block_data");
                    tag(3, "block_id");
                    stream.zigzag(blockId);
                    uint8_t end = 0;
                    stream.u8(end);
                }
                tag(10, "components");
                tag(10, "minecraft:destructible_by_mining");
                tag(5, "value");
                stream.le(hardness);
                uint8_t end = 0;
                for (int i = 0; i < 3; ++i)
                    stream.u8(end);
                return entry;
            };
            const auto fast = customBlock("test:mine_ore", 0.0001f, 10147);
            const auto instant = customBlock("test:instant_ore", 0.0f, 10088);
            const auto unbreakable = customBlock("test:unbreakable_ore", -1.0f);
            std::map<int, std::string> blockItems;
            t.Equal(RegisterCustomBlocks({fast, instant, unbreakable}, blockItems), size_t{3},
                    "the network definitions register three custom blocks");
            t.Check(blockItems.size() == 2 && blockItems[-9892] == fast.name &&
                        blockItems[-9833] == instant.name,
                    "missing registry entries use signed block item IDs, not palette order");
            palette.SetSequential(false);
            const auto registerBlock = [&](const char* name) {
                const int32_t hash = BlockPalette::HashState(name, {});
                palette.LearnName(hash, name);
                return palette.Intern(hash);
            };
            const uint16_t torch = registerBlock("minecraft:torch");
            const uint16_t stone = registerBlock("minecraft:stone");
            session.NetLevel().EnsureChunk(0, 0);
            {
                auto& level = session.NetLevel();
                AimHit target;
                target.kind = AimHit::Kind::Block;
                target.bx = 2;
                target.by = 64;
                target.bz = 8;
                glm::dvec3 lo{}, hi{};
                const auto outline = [&]() {
                    return worldview::BedrockOutline(target, level, palette, nullptr,
                                                     &session.BlockEntities(), lo, hi);
                };
                t.Check(!outline(), "stale hit on air has no outline");
                level.SetBlock(2, 64, 8, stone);
                t.Check(outline() && lo == glm::dvec3(2, 64, 8) && hi == glm::dvec3(3, 65, 9),
                        "outline follows the current block");
                target.buildAssist = true;
                t.Check(!outline(), "downward placement assist does not create a visible target");
                target.buildAssist = false;
                target.kind = AimHit::Kind::Entity;
                t.Check(!outline(), "entity hit suppresses the block behind it");
                target.kind = AimHit::Kind::Block;
                const auto chest = registerBlock("minecraft:chest");
                level.SetBlock(2, 64, 8, chest);
                level.SetBlock(3, 64, 8, chest);
                t.Check(outline() && hi.x <= 3, "adjacent unpaired chests stay separate");
                auto data = json::Value::MakeObject();
                data.Set("pairx", json::Value(3));
                data.Set("pairz", json::Value(8));
                session.BlockEntities().Set(2, 64, 8, data);
                t.Check(outline() && hi.x > 3 && lo.x < 3, "paired chest has one enclosing outline");
                target.bx = 3;
                t.Check(outline() && lo.x < 3 && hi.x > 3, "one-sided pairing works from either chest half");
                target.bx = 2;
                level.SetBlock(3, 64, 8, 0);
                t.Check(outline() && hi.x <= 3, "removed chest half stops extending the outline");
                session.BlockEntities().Remove(2, 64, 8);
                using State = BlockPalette::StateValue;
                level.SetBlock(2, 64, 8, registerBlock("minecraft:water"));
                t.Check(!outline(), "bucket hit on water does not draw a block outline");
                const auto bedHalf = [&](int head) {
                    const std::vector<std::pair<std::string, State>> states{
                        {"direction", {State::Int, 0, {}}},
                        {"head_piece_bit", {State::Bool, head, {}}},
                        {"occupied_bit", {State::Bool, 0, {}}}};
                    const auto hash = BlockPalette::HashState("minecraft:bed", states);
                    palette.LearnState(hash, "minecraft:bed", states);
                    return palette.Intern(hash);
                };
                level.SetBlock(2, 64, 8, bedHalf(0));
                level.SetBlock(2, 64, 9, bedHalf(1));
                t.Check(outline() && lo.z == 8 && hi.z == 10, "bed spans both matching halves");
                target.bz = 9;
                t.Check(outline() && lo.z == 8 && hi.z == 10, "bed outline is independent of aimed half");
                target.bz = 8;
                level.SetBlock(2, 64, 9, 0);
                const auto potatoes =
                    BlockPalette::HashState("minecraft:potatoes", {{"growth", {State::Int, 0, {}}}});
                palette.LearnState(potatoes, "minecraft:potatoes", {{"growth", {State::Int, 0, {}}}});
                level.SetBlock(2, 64, 8, palette.Intern(potatoes));
                t.Check(outline() && hi.y > 64.085 && hi.y < 64.086,
                        "young potatoes use visual height instead of the taller pick box");

                level.SetBlock(2, 64, 8, registerBlock("minecraft:undyed_shulker_box"));
                auto east = json::Value::MakeObject();
                east.Set("facing", json::Value(5));
                session.BlockEntities().Set(2, 64, 8, east);
                session.BlockEntities().SetLidOpen(2, 64, 8, true);
                t.Check(outline() && hi.x == 3, "a closed shulker box is one block");
                for (int i = 0; i < 24; ++i)
                    session.TickLids();
                t.Check(outline() && lo.x == 2 && hi.x == 3.5 && hi.y == 65,
                        "the outline of a shulker box includes its lid");
                const auto aimed = Raycast(
                    level, nullptr, {},
                    [](const entity::Entity&) {
                        return glm::vec2(0);
                    },
                    glm::dvec3(6.5, 64.5, 8.5), glm::dvec3(-1, 0, 0), 5.0);
                t.Check(aimed.kind == AimHit::Kind::Block && aimed.bx == 2 && aimed.distance == 3.0,
                        "the crosshair stops at the open lid");
                session.BlockEntities().SetLidOpen(2, 64, 8, false);
                for (int i = 0; i < 24; ++i)
                    session.TickLids();
                t.Check(outline() && hi.x == 3 && level.ShulkerLids().empty(),
                        "a closed shulker box is no longer looked at");
                session.BlockEntities().Remove(2, 64, 8);
                level.SetBlock(2, 64, 8, 0);

                ui::HudItem hand;
                t.Check(!worldview::AdventureOutline("minecraft:stone", hand, true) &&
                            worldview::AdventureOutline("minecraft:chest", hand, false),
                        "adventure empty hand only highlights usable targets");
                hand.name = "minecraft:stone";
                hand.count = 1;
                hand.canPlaceOn = {"dirt"};
                hand.canDestroy = {"minecraft:stone"};
                t.Check(worldview::AdventureOutline("minecraft:dirt", hand, false) &&
                            worldview::AdventureOutline("minecraft:stone", hand, true) &&
                            !worldview::AdventureOutline("minecraft:stone", hand, false),
                        "adventure placement and mining permissions are independent");
            }
            for (int x : {2, 4, 8})
                session.NetLevel().SetBlock(x, 64, 2, torch);
            session.NetLevel().SetBlock(6, 64, 2, stone);
            const uint16_t dirt = registerBlock("minecraft:dirt");
            session.NetLevel().SetBlock(10, 64, 2, dirt);
            session.NetLevel().SetBlock(12, 64, 2, dirt);
            const uint16_t ore = registerBlock("test:mine_ore");
            session.NetLevel().SetBlock(1, 64, 2, ore);
            session.NetLevel().SetBlock(3, 64, 2, ore);
            session.NetLevel().SetBlock(5, 64, 2, registerBlock("test:instant_ore"));
            session.NetLevel().SetBlock(7, 64, 2, registerBlock("test:unbreakable_ore"));
            physics::State grounded;
            grounded.onGround = true;
            MovementProtocolTestAccess::Place(r.player, grounded);
            ui::HudItem held;
            FrameContext f;
            f.live = &session;
            r.Press(Action::Attack);
            const auto mine = [&](int x, double elapsed = 0.05) {
                auto& aim = r.interactionPlayer.aimHit;
                aim.kind = AimHit::Kind::Block;
                aim.bx = x;
                aim.by = 64;
                aim.bz = 2;
                aim.face = 1;
                interaction::InteractionTestAccess::BreakTick(r.interactionPlayer, f, held, elapsed);
                bool loaded = false;
                return session.NetLevel().GetBlock(x, 64, 2, loaded) == 0 && loaded;
            };
            const auto endStone = registerBlock("minecraft:end_stone");
            for (int x : {9, 11})
                session.NetLevel().SetBlock(x, 64, 2, endStone);
            held.name = "minecraft:stone_pickaxe";
            held.count = 1;
            held.enchants = {{15, 1}};
            t.Check(!mine(9, 2.0) && !r.interactionPlayer.localCrack.active,
                    "starting a server-authoritative break does not spend the idle tick");
            for (int tick = 1; tick < 15; ++tick)
                t.Check(!mine(9), "Efficiency I stone pickaxe needs 15 elapsed ticks on end stone");
            t.Check(mine(9), "end stone breaks on the fifteenth elapsed tick");
            for (int tick = 0; tick < 5; ++tick)
                t.Check(!mine(11), "held attack waits through the break delay");
            for (int tick = 1; tick < 15; ++tick)
                t.Check(!mine(11), "the next end stone takes the same number of ticks");
            t.Check(mine(11), "held attack completes the second end stone after 15 ticks");
            for (int tick = 0; tick < 5; ++tick)
                mine(7);
            held = {};
            t.Check(mine(2), "a torch breaks in a single Survival tick");
            t.Check(!mine(4, 0.004), "a short render frame cannot chain another instant block");
            t.Check(mine(4, 0.0461), "holding attack breaks the next one-tick block on the next tick");
            const auto oneTickOnStone = [&] {
                r.Idle();
                mine(7);
                r.Press(Action::Attack);
                mine(6);
                mine(6);
                return r.interactionPlayer.localCrack.progress;
            };
            const float dry = oneTickOnStone();
            session.NetLevel().SetBlock(0, 1, 0, registerBlock("minecraft:water"));
            const float submerged = oneTickOnStone();
            t.Check(dry > 0.0f && std::abs(dry - submerged * 5.0f) < 1e-6f,
                    "mining with the eyes in water takes five times as long");
            grounded.onGround = false;
            MovementProtocolTestAccess::Place(r.player, grounded);
            t.Check(mine(1) && mine(3),
                    "0.0001-hardness custom blocks chain in one tick even underwater and airborne");
            t.Check(!mine(7) && !r.interactionPlayer.localCrack.active,
                    "negative custom hardness prevents mining");
            t.Check(mine(5), "zero custom hardness breaks instantly");
            session.NetLevel().SetBlock(0, 1, 0, 0);
            grounded.onGround = true;
            MovementProtocolTestAccess::Place(r.player, grounded);
            for (int tick = 0; tick < 5; ++tick)
                t.Check(!mine(10), "zero custom hardness gives a five-tick break delay");
            held.name = "minecraft:diamond_shovel";
            held.count = 1;
            held.enchants = {{15, 5}};
            t.Check(mine(10) && mine(12), "Efficiency V also chains successive one-tick Survival breaks");
            held = {};
            bool brokeStone = false;
            for (int tick = 0; tick < 300 && !brokeStone; ++tick)
                brokeStone = mine(6);
            t.Check(brokeStone, "the held attack finishes ordinary Survival mining");
            for (int tick = 0; tick < 4; ++tick)
                t.Check(!mine(8), "multi-tick Survival mining retains its post-break delay");
            // The server can finish an ore before local prediction. The next ray may already
            // point through it at a different block, even before the mouse release arrives.
            r.Idle();
            mine(7);
            r.Press(Action::Attack);
            session.NetLevel().SetBlock(13, 64, 2, stone);
            session.NetLevel().SetBlock(14, 64, 2, torch);
            mine(13);
            mine(13);
            session.NetLevel().SetBlock(13, 64, 2, 0);
            t.Check(!mine(14) && !r.interactionPlayer.localCrack.active,
                    "server removal must not immediately mine the next block");
            r.Idle();
            mine(14);
            r.Press(Action::Attack);
            t.Check(mine(14), "a new attack can break the adjacent block immediately");
            r.Idle();
            mine(7);
            r.Press(Action::Attack);
            session.NetLevel().SetBlock(15, 64, 2, stone);
            mine(15);
            mine(15);
            session.NetLevel().SetBlock(15, 64, 2, torch);
            t.Check(!mine(15) && !r.interactionPlayer.localCrack.active,
                    "a replacement at the same coordinates cannot inherit a pending break");
            RegisterCustomBlocks({}, blockItems);
            t.Check(!G().serverBlocks.MiningHardness("test:mine_ore"),
                    "world replacement clears custom mining data");
            palette.SetSequential(sequential);
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            r.input.SetCaptured(true);
            const auto answered = [&] {
                return interaction::InteractionTestAccess::PressAnswered(r.interactionPlayer);
            };
            ReceiveGameMode(session, ui::GameMode::Creative);
            r.player.Equipped().hotbar[0].name = "minecraft:apple";
            r.player.Equipped().hotbar[0].count = 3;
            FrameContext f;
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            const auto edible = [&] {
                return interaction::InteractionTestAccess::CanEat(r.interactionPlayer, session,
                                                                  "minecraft:apple");
            };
            t.Check(!edible(), "food cannot be eaten in creative mode");

            ReceiveGameMode(session, ui::GameMode::Survival);
            f = FrameContext{};
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(!edible(), "food cannot be eaten while the hunger bar is full");

            ReceiveHunger(session, 12);
            f = FrameContext{};
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(edible(), "food can be eaten in survival mode");
            t.Check(!answered() && !r.interactionPlayer.ItemInUse(),
                    "nothing is used while the use key is up");
            t.Check(r.modInteractions.empty(), "mods are not asked about an idle use key");
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("eater", 1, kBedrockProtocol);
            const auto answered = [&] {
                return interaction::InteractionTestAccess::PressAnswered(r.interactionPlayer);
            };
            std::vector<proto::InventoryTransactionPacket> sent;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& body) {
                if (id != proto::InventoryTransactionPacket::kId)
                    return;
                net::ReadStream in(body.data(), body.size());
                proto::InventoryTransactionPacket p;
                if (proto::Read(in, p))
                    sent.push_back(std::move(p));
            });
            const auto use = [&](size_t i) {
                return i < sent.size()
                           ? std::get_if<proto::TransactionUseItem>(&sent[i].transaction.transactionData)
                           : nullptr;
            };
            const auto release = [&](size_t i) {
                return i < sent.size() ? std::get_if<proto::TransactionTransactionDataCase2>(
                                             &sent[i].transaction.transactionData)
                                       : nullptr;
            };
            r.input.SetCaptured(true);
            ReceiveHunger(session, 12);
            r.player.Equipped().hotbar[0].name = "minecraft:apple";
            r.player.Equipped().hotbar[0].count = 3;

            r.Press(Action::Use);
            FrameContext f;
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(answered() && r.interactionPlayer.ItemInUse(), "pressing use with food starts eating");
            t.Equal(sent.size(), size_t{1}, "starting to eat sends one transaction");
            const auto* start = use(0);
            t.Check(start && start->actionType == proto::TransactionUseItemActionType::ClickAir,
                    "eating starts with a click in the air");
            t.Check(start && start->triggerType == proto::TransactionUseItemTriggerType::Unknown,
                    "the click in the air leaves the trigger type unset");
            t.Check(start && start->clientPrediction == proto::TransactionUseItemClientPrediction::Failure,
                    "the click in the air leaves the client prediction unset");
            t.Check(start && start->face == 255 && start->hand == proto::TransactionUseItemHand::MainHand,
                    "the click in the air has no face and uses the main hand");

            r.Idle();
            f = FrameContext{};
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(!r.interactionPlayer.ItemInUse(), "letting go of use stops eating");
            t.Equal(sent.size(), size_t{2}, "letting go early sends one release");
            const auto* early = release(1);
            t.Check(early && early->actionType == proto::TransactionTransactionDataCase2ActionType::Release,
                    "letting go early releases the item instead of consuming it");

            sent.clear();
            ReceiveGameMode(session, ui::GameMode::Creative);
            ReceiveHunger(session, 20);
            r.player.Equipped().hotbar[0].name = "minecraft:potion";
            r.player.Equipped().hotbar[0].count = 1;
            r.Press(Action::Use);
            f = FrameContext{};
            f.frameStart += std::chrono::milliseconds(250);
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(r.interactionPlayer.ItemInUse(), "Creative players can drink a potion at full hunger");
            t.Check(use(0) && use(0)->actionType == proto::TransactionUseItemActionType::ClickAir,
                    "starting a Creative potion sends an air-use transaction");
            r.Idle();
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);

            sent.clear();
            const float eye[3] = {1, 2, 3};
            session.Carried().useOffhand = true;
            session.Actions().SendUseItemInAir(eye, true);
            session.Actions().SendReleaseItem(eye);
            t.Check(use(0) && use(0)->hotbarSlot == 0 &&
                        use(0)->hand == proto::TransactionUseItemHand::OffHand,
                    "an off-hand click in the air reports hotbar slot 0");
            t.Check(release(1) && release(1)->hotbarSlot == 0 && release(1)->hand == 1 &&
                        release(1)->actionType == proto::TransactionTransactionDataCase2ActionType::Release,
                    "an off-hand release reports hotbar slot 0 and never consumes");
            t.Check(use(0) && use(0)->playerPos.x == 1 && use(0)->playerPos.y == 2 &&
                        use(0)->playerPos.z == 3,
                    "before any movement input the given position is used");
            session.Observers().SetSentTap({});
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("cooldown-eater", 1, kBedrockProtocol);
            const auto answered = [&] {
                return interaction::InteractionTestAccess::PressAnswered(r.interactionPlayer);
            };
            proto::ItemRegistryPacket registry;
            registry.itemstates.push_back(CooldownItem("minecraft:apple", 5, "test:food"));
            session.InjectIncoming(registry.kId, net::Encode(registry));
            proto::InventorySlotPacket slot;
            slot.windowId = proto::WindowIDVarint::Inventory;
            slot.slot = 0;
            slot.item.networkId = 5;
            slot.item.count = 3;
            session.InjectIncoming(slot.kId, net::Encode(slot));
            proto::ClientStartItemCooldownPacket cooldown{"test:food", 2};
            session.InjectIncoming(cooldown.kId, net::Encode(cooldown));
            int sent = 0;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>&) {
                if (id == proto::InventoryTransactionPacket::kId)
                    ++sent;
            });
            r.input.SetCaptured(true);
            ReceiveHunger(session, 12);
            r.player.Equipped().hotbar[0].name = "minecraft:apple";
            r.player.Equipped().hotbar[0].count = 3;
            r.Press(Action::Use);
            FrameContext f;
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(answered() && !r.interactionPlayer.ItemInUse(),
                    "a received food cooldown sends the use attempt without starting local eating");
            r.interactionPlayer.UpdateGameInput(f, r.View(false));
            t.Equal(sent, 1, "a cooldown-blocked early use is not sent a second time in block-use input");
            r.Idle();
            f = FrameContext{};
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Equal(sent, 1, "releasing a cooldown-blocked use does not release an unstarted item action");
            session.Cooldowns().running.Tick();
            session.Cooldowns().running.Tick();
            r.Press(Action::Use);
            f = FrameContext{};
            f.frameStart += std::chrono::milliseconds(250);
            f.live = &session;
            r.interactionPlayer.UpdateEatingAndDrinking(f, session);
            t.Check(answered() && r.interactionPlayer.ItemInUse(),
                    "local eating starts again after the server cooldown expires");
            t.Equal(sent, 2, "the next use after cooldown sends one new attempt");
            session.Observers().SetSentTap({});
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("held-food", 7, 2193);
            MovementProtocolTestAccess::Initialize(session);
            MovementProtocolTestAccess::SettleColumn(session, 0, 0);
            session.Movement().SetPose(0.5f, 64, 0.5f, 0, 0);
            r.player.ReplayPlace(0.5, 64, 0.5);
            proto::ItemRegistryPacket registry;
            proto::ItemstatesEntry definition;
            definition.name = "minecraft:golden_apple";
            definition.runtimeId = 45;
            registry.itemstates.push_back(definition);
            session.InjectIncoming(registry.kId, net::Encode(registry));
            proto::InventorySlotPacket slot;
            slot.windowId = proto::WindowIDVarint::Inventory;
            slot.slot = 0;
            slot.item.networkId = 45;
            slot.item.count = 3;
            session.InjectIncoming(slot.kId, net::Encode(slot));
            r.player.Equipped().hotbar[0].name = "minecraft:golden_apple";
            r.player.Equipped().hotbar[0].count = 3;
            r.input.SetCaptured(true);
            r.input.OnMouseDown(Mouse::Right);
            struct Air final : physics::World {
                physics::BlockShape Query(int, int, int) const override {
                    return {};
                }
            } air;
            int airUses = 0, releases = 0, legacyConsumes = 0;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& body) {
                if (id != proto::InventoryTransactionPacket::kId)
                    return;
                net::ReadStream stream(body.data(), body.size());
                proto::InventoryTransactionPacket packet;
                if (!proto::Read(stream, packet))
                    return;
                if (const auto* use =
                        std::get_if<proto::TransactionUseItem>(&packet.transaction.transactionData))
                    airUses += use->actionType == proto::TransactionUseItemActionType::ClickAir;
                if (const auto* release = std::get_if<proto::TransactionTransactionDataCase2>(
                        &packet.transaction.transactionData)) {
                    releases +=
                        release->actionType == proto::TransactionTransactionDataCase2ActionType::Release;
                    legacyConsumes +=
                        release->actionType == proto::TransactionTransactionDataCase2ActionType::Consume;
                }
            });
            std::chrono::steady_clock::time_point now{};
            const auto frame = [&] {
                r.inputManager.Poll();
                FrameContext context;
                context.frameStart = now;
                now += std::chrono::milliseconds(50);
                context.live = &session;
                context.dt = 0.05f;
                r.interactionPlayer.UpdateEatingAndDrinking(context, session);
                MovementProtocolTestAccess::Tick(r.player, session, r.inputManager, r.camera, air);
                interaction::InteractionTestAccess::BlockUse(r.interactionPlayer, context, r.View(false));
            };
            for (int tick = 0; tick < 32; ++tick)
                frame();
            t.Check(
                airUses == 1 && releases == 0 && r.interactionPlayer.ItemInUse(),
                "held golden apple at full hunger starts once without repeated air-use attempts during eating");
            frame();
            t.Check(airUses == 2 || !r.interactionPlayer.ItemInUse(),
                    "a golden apple finishes after exactly 32 ticks of use, not 33");
            for (int tick = 0; tick < 8; ++tick)
                frame();
            t.Check(airUses == 2 && r.interactionPlayer.ItemInUse(),
                    "held food can restart through ordinary air use after the first timer completes");
            t.Equal(legacyConsumes, 0,
                    "client food continuation does not invent the server-only legacy Consume transaction");
            r.input.OnMouseUp(Mouse::Right);
            frame();
            t.Check(releases == 1 && !r.interactionPlayer.ItemInUse(),
                    "releasing during the restarted use sends one cancellation and stops local use");
            frame();
            t.Check(airUses == 2 && releases == 1,
                    "an idle frame cannot restart eating or duplicate its release");
            session.Observers().SetSentTap({});
        }
        CheckHeldItemUse(t);
        {
            // The backend can repeat a button-down notification while that
            // button is already held. It must not become a second press or a
            // second placement on the next render frame.
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("single-placement", 1, kBedrockProtocol);
            auto& palette = G().blockPalette;
            const bool sequential = palette.Sequential();
            palette.SetSequential(false);
            const int32_t stoneHash = BlockPalette::HashState("minecraft:stone", {});
            palette.LearnName(stoneHash, "minecraft:stone");
            const uint16_t stone = palette.Intern(stoneHash);
            session.NetLevel().EnsureChunk(0, 0);
            for (int x : {2, 4, 6})
                session.NetLevel().SetBlock(x, 64, 2, stone);
            proto::ItemRegistryPacket registry;
            proto::ItemstatesEntry definition;
            definition.name = "minecraft:stone";
            definition.runtimeId = 55;
            registry.itemstates.push_back(definition);
            session.InjectIncoming(registry.kId, net::Encode(registry));
            proto::InventorySlotPacket slot;
            slot.windowId = proto::WindowIDVarint::Inventory;
            slot.slot = 0;
            slot.item.networkId = 55;
            slot.item.count = 64;
            slot.item.blockRuntimeId = static_cast<uint32_t>(stoneHash);
            session.InjectIncoming(slot.kId, net::Encode(slot));
            r.player.Equipped().hotbar[0].name = "minecraft:stone";
            r.player.Equipped().hotbar[0].count = 64;
            r.player.Equipped().hotbar[0].blockRuntimeId = static_cast<uint32_t>(stoneHash);
            std::vector<proto::TransactionUseItem> placements;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& body) {
                if (id != proto::InventoryTransactionPacket::kId)
                    return;
                net::ReadStream stream(body.data(), body.size());
                proto::InventoryTransactionPacket packet;
                if (proto::Read(stream, packet))
                    if (const auto* use =
                            std::get_if<proto::TransactionUseItem>(&packet.transaction.transactionData))
                        placements.push_back(*use);
            });
            const auto frame = [&](int x) {
                r.inputManager.Poll();
                r.interactionPlayer.aimHit.kind = AimHit::Kind::Block;
                r.interactionPlayer.aimHit.bx = x;
                r.interactionPlayer.aimHit.by = 64;
                r.interactionPlayer.aimHit.bz = 2;
                r.interactionPlayer.aimHit.face = 1;
                r.interactionPlayer.aimHit.point = {x + 0.5, 65, 2.5};
                FrameContext context;
                context.live = &session;
                interaction::InteractionTestAccess::BlockUse(r.interactionPlayer, context, r.View(false));
            };
            r.input.SetCaptured(true);
            r.input.OnMouseDown(Mouse::Right);
            frame(2);
            t.Check(placements.size() == 1 &&
                        placements[0].triggerType == proto::TransactionUseItemTriggerType::PlayerInput &&
                        session.Carried().inventory.hotbar[0].count == 63,
                    "one right-button press emits one placement and predicts one item decrement");
            r.input.OnMouseDown(Mouse::Right);
            frame(4);
            t.Check(placements.size() == 1 && session.Carried().inventory.hotbar[0].count == 63,
                    "duplicate down notification while held cannot place a second block");
            r.input.OnMouseUp(Mouse::Right);
            frame(4);
            t.Equal(placements.size(), size_t{1}, "releasing the button never places a block");
            r.input.OnMouseDown(Mouse::Right);
            frame(6);
            t.Check(placements.size() == 2 && session.Carried().inventory.hotbar[0].count == 62,
                    "a genuine second press remains responsive without a blanket click cooldown");
            r.input.OnMouseUp(Mouse::Right);
            frame(6);
            const int32_t chestHash = BlockPalette::HashState("minecraft:chest", {});
            palette.LearnName(chestHash, "minecraft:chest");
            session.NetLevel().SetBlock(8, 64, 2, palette.Intern(chestHash));
            definition.name = "minecraft:bow";
            definition.runtimeId = 56;
            registry.itemstates.push_back(definition);
            session.InjectIncoming(registry.kId, net::Encode(registry));
            slot.item.networkId = 56;
            slot.item.count = 1;
            slot.item.blockRuntimeId = 0;
            session.InjectIncoming(slot.kId, net::Encode(slot));
            r.player.ReadEquipment(session);
            t.Check(r.player.Equipped().held().name == "minecraft:bow",
                    "the player holds the item of the last inventory packet");
            t.Check(!detail::HasAmmo(r.player.Equipped(), &session, "minecraft:bow"),
                    "the interaction fixture holds a bow with no ammunition");
            r.input.OnMouseDown(Mouse::Right);
            frame(8);
            t.Check(placements.size() == 3 && placements.back().blockPosition.x == 8 &&
                        placements.back().clientPrediction ==
                            proto::TransactionUseItemClientPrediction::Success,
                    "an empty bow can still interact with a chest before its own item-use checks");
            session.Observers().SetSentTap({});
            palette.SetSequential(sequential);
        }
        {
            // Glowstone charges a respawn anchor and a charged anchor is used by any click.
            // Neither places the held block next to it.
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("anchors", 1, kBedrockProtocol);
            auto& palette = G().blockPalette;
            const bool sequential = palette.Sequential();
            palette.SetSequential(false);
            const std::string anchorName = "minecraft:respawn_anchor", glowstoneName = "minecraft:glowstone";
            std::vector<int32_t> charges;
            for (int charge = 0; charge <= 4; ++charge) {
                BlockPalette::StateValue value;
                value.kind = BlockPalette::StateValue::Int;
                value.i = charge;
                const std::vector<std::pair<std::string, BlockPalette::StateValue>> states{
                    {"respawn_anchor_charge", value}};
                charges.push_back(BlockPalette::HashState(anchorName, states));
                palette.LearnName(charges.back(), anchorName);
                palette.LearnState(charges.back(), anchorName, states);
            }
            const int32_t glowstone = BlockPalette::HashState(glowstoneName, {});
            palette.LearnName(glowstone, glowstoneName);
            auto& level = session.NetLevel();
            level.EnsureChunk(0, 0);

            proto::ItemRegistryPacket registry;
            const auto define = [&](const std::string& name, int16_t id) {
                proto::ItemstatesEntry definition;
                definition.name = name;
                definition.runtimeId = id;
                registry.itemstates.push_back(definition);
            };
            define(glowstoneName, 71);
            define(anchorName, 72);
            session.InjectIncoming(registry.kId, net::Encode(registry));
            const auto hold = [&](const std::string& name, int16_t id, int32_t block) {
                proto::InventorySlotPacket slot;
                slot.windowId = proto::WindowIDVarint::Inventory;
                slot.slot = 0;
                slot.item.networkId = id;
                slot.item.count = 64;
                slot.item.blockRuntimeId = static_cast<uint32_t>(block);
                session.InjectIncoming(slot.kId, net::Encode(slot));
                r.player.Equipped().hotbar[0].name = name;
                r.player.Equipped().hotbar[0].count = 64;
                r.player.Equipped().hotbar[0].blockRuntimeId = static_cast<uint32_t>(block);
            };
            const auto click = [&](int x) {
                r.input.OnMouseDown(Mouse::Right);
                r.inputManager.Poll();
                r.interactionPlayer.aimHit.kind = AimHit::Kind::Block;
                r.interactionPlayer.aimHit.bx = x;
                r.interactionPlayer.aimHit.by = 64;
                r.interactionPlayer.aimHit.bz = 2;
                r.interactionPlayer.aimHit.face = 1;
                r.interactionPlayer.aimHit.point = {x + 0.5, 65, 2.5};
                FrameContext context;
                context.live = &session;
                interaction::InteractionTestAccess::BlockUse(r.interactionPlayer, context, r.View(false));
                r.input.OnMouseUp(Mouse::Right);
                r.inputManager.Poll();
                interaction::InteractionTestAccess::BlockUse(r.interactionPlayer, context, r.View(false));
            };
            const auto charge = [&](int x) {
                return palette.StateInt(level.GetBlock(x, 64, 2), "respawn_anchor_charge", -1);
            };
            const auto server = [&](int x, int32_t block) {
                proto::UpdateBlockPacket update;
                update.position = {x, 64, 2};
                update.blockRuntimeId = static_cast<uint32_t>(block);
                session.InjectIncoming(update.kId, net::Encode(update));
                MovementProtocolTestAccess::FinishBlockUpdates(session);
            };
            r.input.SetCaptured(true);

            level.SetBlock(2, 64, 2, palette.Intern(charges[0]));
            hold(glowstoneName, 71, glowstone);
            click(2);
            t.Check(charge(2) == 1 && level.GetBlock(2, 65, 2) == 0,
                    "glowstone charges an anchor at once instead of being placed on it");
            server(2, charges[0]);
            t.Equal(charge(2), 0, "a server that refuses the charge is followed immediately");

            MovementProtocolTestAccess::SetPing(session, 60000.0f);
            click(2);
            server(2, charges[0]);
            t.Equal(charge(2), 1, "an update sent before the server saw the click does not undo the charge");
            click(2);
            server(2, charges[1]);
            t.Equal(charge(2), 2, "confirming the first charge keeps the second one");
            server(2, charges[4]);
            t.Equal(charge(2), 4, "a state that no click replaced always comes from the server");
            MovementProtocolTestAccess::SetPing(session, -1.0f);

            hold(anchorName, 72, charges[0]);
            click(2);
            t.Check(level.GetBlock(2, 65, 2) == 0, "a charged anchor is used even with a block in hand");
            level.SetBlock(4, 64, 2, palette.Intern(charges[0]));
            click(4);
            t.Check(palette.Name(level.GetBlock(4, 65, 2)) == anchorName,
                    "an empty anchor lets another block be placed on it");
            level.SetBlock(6, 64, 2, palette.Intern(charges[4]));
            hold(glowstoneName, 71, glowstone);
            click(6);
            t.Check(charge(6) == 4 && level.GetBlock(6, 65, 2) == 0,
                    "a full anchor is used rather than overcharged");
            palette.SetSequential(sequential);
        }
        {
            InteractionRig r;
            bedrock::GameSession session;
            session.BeginReplayMode("dropper", 1, kBedrockProtocol);
            std::vector<std::string> swings;
            bool dropSent = false;
            session.Observers().SetSentTap([&](uint32_t id, const std::vector<uint8_t>& body) {
                dropSent = dropSent || id == proto::ItemStackRequestPacket::kId ||
                           id == proto::InventoryTransactionPacket::kId;
                if (id != proto::AnimatePacket::kId)
                    return;
                net::ReadStream in(body.data(), body.size());
                proto::AnimatePacket p;
                if (proto::Read(in, p) && p.actionId == proto::AnimatePacketActionId::SwingArm)
                    swings.push_back(p.swingSource.value_or(std::string()));
            });
            const uint32_t before = r.interactionPlayer.selfSwing;
            r.interactionPlayer.DropSelected(session, false);
            t.Check(!dropSent && swings.empty(), "dropping from an empty slot neither drops nor swings");
            t.Equal(r.interactionPlayer.selfSwing, before, "dropping from an empty slot keeps the arm still");

            proto::InventorySlotPacket slot;
            slot.windowId = proto::WindowIDVarint::Inventory;
            slot.slot = 0;
            slot.item.networkId = 5;
            slot.item.count = 3;
            session.InjectIncoming(proto::InventorySlotPacket::kId, net::Encode(slot));
            r.interactionPlayer.DropSelected(session, false);
            t.Check(dropSent, "dropping a held item sends the drop");
            t.Equal(r.interactionPlayer.selfSwing, before + 1, "dropping swings the local arm");
            t.Check(swings.size() == 1 && swings[0] == "dropitem", "dropping tells the server the arm swung");
            session.Observers().SetSentTap({});
        }
        return t.Finish();
    }
}
