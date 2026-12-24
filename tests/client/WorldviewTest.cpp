#include "client/features/worldview/GameTick.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/features/worldview/LocalPlayerView.hpp"
#include "SelfTestGlobals.hpp"
#include "client/systems/renderer/gpu/mods/ModGpuHub.hpp"
#include "network/Stream.hpp"

#include <gtest/gtest.h>
#include <cstdlib>

#include <algorithm>

namespace {
    using namespace perlin;

    template <class P> void Inject(GameSession& s, const P& packet) {
        s.InjectIncoming(P::kId, net::Encode(packet));
    }

    class FakeWindow : public ModHost::Window {
    public:
        bool Available() const override {
            return false;
        }
        void Quit() override {}
        void SetClipboard(const std::string&) override {}
        std::string GetClipboard() override {
            return {};
        }
        void OpenUrl(const std::string&) override {}
        void SetTitle(const std::string&) override {}
        void ReleaseCursor() override {}
        bool Focused() override {
            return true;
        }
        bool Minimized() override {
            return false;
        }
    };

    struct Rig {
        Options options;
        FakeWindow window;
        mods::UiRequest uiRequest;
        Camera camera;
        ui::HudState hudState;
        std::unique_ptr<LevelRenderer> levelRenderer;
        HandRenderer handRenderer;
        Input input;
        InputManager inputManager{input, options};
        entity::EntityTracker previewEntities;
        LocalPlayer player;
        ui::ChatLog chat;
        entity::EntityRenderer entityRenderer{test::G().uiAssets, test::G().mcFont, test::G().blockRegistry,
                                              test::G().serverPacks, test::G().materials};
        audio::AudioEngine audioEngine;
        audio::SoundSystem sounds{audioEngine};
        particle::ParticleSystem particles;
        std::unique_ptr<RenderContext> renderer;
        std::unique_ptr<GameSession> session = std::make_unique<bedrock::GameSession>();
        TaskGroup tasks;
        float rainLevel = 0.0f, thunderLevel = 0.0f;
        float previousRain = 0.0f, previousThunder = 0.0f;
        BlockLightFlicker blockLight;
        std::unique_ptr<FrameLoop> loop = std::make_unique<FrameLoop>(options);
        int hudTicks = 0;
        int heldItemTicks = -1;
        ModHost modHost{ModHost::Deps{test::G().modManager,
                                      window,
                                      uiRequest,
                                      test::G().modGpuHub,
                                      test::G().texturePack,
                                      camera,
                                      options,
                                      hudState,
                                      levelRenderer,
                                      handRenderer,
                                      input,
                                      inputManager,
                                      previewEntities,
                                      player,
                                      chat,
                                      entityRenderer,
                                      sounds,
                                      audioEngine,
                                      particles,
                                      renderer,
                                      session,
                                      tasks,
                                      rainLevel,
                                      thunderLevel,
                                      [] {
                                          return ModHost::ScreenFlags{};
                                      },
                                      [] {
                                          return ModHost::FrameStats{};
                                      },
                                      [] {
                                          return uint64_t{0};
                                      },
                                      [] {
                                          return false;
                                      },
                                      [] {
                                          return false;
                                      },
                                      [] {},
                                      [] {},
                                      [] {},
                                      [] {},
                                      [](const std::string&) {},
                                      [] {
                                          return LocalBreakState{};
                                      },
                                      {},
                                      {}}};
        worldview::GameTick tick{worldview::GameTick::Deps{modHost, input, inputManager, handRenderer, sounds,
                                                           camera, player, blockLight, rainLevel,
                                                           previousRain, thunderLevel, previousThunder,
                                                           [this] {
                                                               hudTicks++;
                                                           },
                                                           [this] {
                                                               return heldItemTicks;
                                                           }}};

        replay::ReplayController replayCtl;
        worldview::LocalPlayerView playerView{worldview::LocalPlayerView::Deps{
            BlockRegistry::Instance(), modHost, options, camera, player, handRenderer, replayCtl}};

        FrameContext Frame(float dt, bool live) {
            FrameContext f;
            f.dt = dt;
            f.live = live ? session.get() : nullptr;
            return f;
        }
    };
}

namespace perlin::test {
    TEST(WorldviewPreview, HudTicksWithoutASession) {
        if (!std::getenv("PERLIN_PREVIEW"))
            GTEST_SKIP() << "Set PERLIN_PREVIEW to run the preview tests";
        Rig r;
        FrameContext f = r.Frame(0.05f, false);
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.hudTicks, 1);
    }

    TEST(Worldview, HudTicksWholeTicks) {
        Rig r;
        FrameContext f = r.Frame(0.025f, false);
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.hudTicks, 0) << "no hud tick before one full tick without a session";
        EXPECT_GT(f.partial, 0.49f) << "half a tick is carried";
        EXPECT_LT(f.partial, 0.51f);
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.hudTicks, 0) << "hud does not tick without a live session or preview";
        EXPECT_LT(f.partial, 0.01f) << "a full tick is consumed";
    }

    TEST(Worldview, LocalPauseFreezesTicks) {
        Rig r;
        FrameContext f = r.Frame(0.1f, true);
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.hudTicks, 2) << "live session ticks the hud once per elapsed game tick";
        const auto partial = f.partial;
        f.localPaused = true;
        for (int i = 0; i < 100; ++i)
            r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.hudTicks, 2) << "local pause freezes gameplay ticks";
        EXPECT_EQ(f.partial, partial) << "local pause leaves the partial tick alone";
        f.localPaused = false;
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.hudTicks, 4) << "resume advances normally without catching up paused time";
    }

    TEST(Worldview, ReplayTicksMoveTheArm) {
        Rig r;
        FrameContext f = r.Frame(0.25f, true);
        f.replayTicks = 0;
        r.handRenderer.Swing(r.options.hand);
        for (int i = 0; i < 4; ++i)
            r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.handRenderer.SwingProgress(0.0f), 0.0f) << "a paused replay holds the arm still";
        f.dt = 0.0f;
        f.replayTicks = 3;
        r.tick.TickGame(f, *r.loop);
        const float slow = r.handRenderer.SwingProgress(0.0f);
        EXPECT_GT(slow, 0.0f) << "the arm moves by the ticks the replay played";
        EXPECT_LT(slow, 1.0f);
    }

    TEST(Worldview, FoodPoseFollowsTheUseClock) {
        Rig r;
        r.player.Equipped().hotbar[0].name = "minecraft:cooked_beef";
        r.player.Equipped().hotbar[0].count = 1;
        r.input.SetCaptured(true);
        r.input.OnMouseDown(Mouse::Right);
        r.inputManager.Poll();
        FrameContext f = r.Frame(0.05f, true);
        r.tick.TickGame(f, *r.loop);
        EXPECT_LT(r.handRenderer.ConsumeTicks(0.5f), 0) << "an unaccepted press leaves the food lowered";
        for (r.heldItemTicks = 0; r.heldItemTicks < 5; ++r.heldItemTicks) {
            r.tick.TickGame(f, *r.loop);
        }
        EXPECT_EQ(r.handRenderer.ConsumeTicks(0.5f), 4.5f)
            << "the render pose interpolates from the accepted use clock";
        r.heldItemTicks = 0;
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.handRenderer.ConsumeTicks(0.5f), 0.5f)
            << "the next accepted use restarts the pose with the same item and button still held";
        r.heldItemTicks = -1;
        r.tick.TickGame(f, *r.loop);
        EXPECT_LT(r.handRenderer.ConsumeTicks(0.5f), 0)
            << "a server stop lowers the food during a held press";
    }

    TEST(Worldview, HandRestsBetweenItems) {
        for (const auto edition : {SessionEdition::Bedrock, SessionEdition::Java}) {
            Rig r;
            if (edition == SessionEdition::Java)
                r.session = std::make_unique<java::GameSession>(java::Version::Release189);
            EXPECT_EQ(r.session->gameEdition(), edition) << "the session speaks the edition under test";
            r.player.Equipped().hotbar[0].name = "minecraft:cooked_beef";
            r.player.Equipped().hotbar[0].count = 64;
            r.input.SetCaptured(true);
            r.input.OnMouseDown(Mouse::Right);
            r.inputManager.Poll();
            FrameContext f = r.Frame(0.05f, true);
            for (int meal = 0; meal < 3; ++meal) {
                SCOPED_TRACE("every item eaten in one press animates and sounds for its whole use");

                for (r.heldItemTicks = 0; r.heldItemTicks < 32; ++r.heldItemTicks) {
                    r.tick.TickGame(f, *r.loop);
                    EXPECT_EQ(r.handRenderer.EatTicks(), r.heldItemTicks + 1);
                }

                r.heldItemTicks = -1;
                r.tick.TickGame(f, *r.loop);
                EXPECT_EQ(r.handRenderer.EatTicks(), 0) << "the hand rests between two items";
            }
            r.heldItemTicks = 31;
            r.tick.TickGame(f, *r.loop);
            r.heldItemTicks = 0;
            r.tick.TickGame(f, *r.loop);
            EXPECT_EQ(r.handRenderer.EatTicks(), 1)
                << "an item started on the tick the last one ends restarts";
        }
    }

    TEST(Worldview, CrossbowDraw) {
        Rig r;
        auto& crossbow = r.player.Equipped().hotbar[0];
        crossbow.name = "minecraft:crossbow";
        crossbow.count = 1;
        crossbow.crossbow.quickCharge = 3;
        Inject(*r.session, proto::SetPlayerGameTypePacket{proto::GameMode::Creative});
        r.input.SetCaptured(true);
        r.input.OnMouseDown(Mouse::Right);
        r.inputManager.Poll();
        FrameContext f = r.Frame(0.05f, true);
        const auto draw = [&](int ticks) {
            for (r.heldItemTicks = 0; r.heldItemTicks < ticks; ++r.heldItemTicks)
                r.tick.TickGame(f, *r.loop);
            r.heldItemTicks = -1;
            r.tick.TickGame(f, *r.loop);
        };
        draw(5);
        EXPECT_LT(r.handRenderer.RangedUseTicks(0.0f), 0)
            << "an interrupted draw lowers the crossbow at once";
        draw(10);
        EXPECT_EQ(r.handRenderer.RangedUseTicks(0.0f), 10.0f)
            << "a finished draw stays drawn while the server loads the arrow";
        crossbow.crossbow.projectile = CrossbowState::Projectile::Arrow;
        r.tick.TickGame(f, *r.loop);
        EXPECT_LT(r.handRenderer.RangedUseTicks(0.0f), 0) << "the loaded crossbow replaces the finished draw";
        crossbow.crossbow.projectile = CrossbowState::Projectile::None;
        draw(10);
        for (int i = 0; i < 10; ++i)
            r.tick.TickGame(f, *r.loop);
        EXPECT_LT(r.handRenderer.RangedUseTicks(0.0f), 0)
            << "a crossbow the server never loads is lowered after half a second";
    }

    TEST(Worldview, WaterVision) {
        Rig r;
        r.loop->waterVisionTime = 5;
        FrameContext f = r.Frame(0.05f, false);
        f.underwater = false;
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.loop->waterVisionTime, 0) << "water vision decays by ten and clamps at zero";
        f.underwater = true;
        for (int i = 0; i < 700; i++)
            r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.loop->waterVisionTime, 600) << "water vision climbs to the 600 tick ceiling";
    }

    TEST(Worldview, WeatherStepsTowardItsTarget) {
        Rig r;
        proto::LevelEventPacket rain;
        rain.event = proto::LevelEventPacketEvent::StartRain;
        Inject(*r.session, rain);
        EXPECT_EQ(r.session->World().RainTarget(), 1.0f) << "rain target follows the start rain event";
        FrameContext f = r.Frame(0.05f, true);
        r.tick.TickGame(f, *r.loop);
        EXPECT_GT(r.rainLevel, 0.0099f) << "rain rises by one hundredth per tick";
        EXPECT_LT(r.rainLevel, 0.0101f);
        EXPECT_EQ(r.previousRain, 0.0f) << "previous rain keeps the level before the step";
        r.tick.TickGame(f, *r.loop);
        EXPECT_GT(r.previousRain, 0.0099f) << "previous rain trails by one tick";
        EXPECT_LT(r.previousRain, 0.0101f);
        for (int i = 0; i < 150; i++)
            r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.rainLevel, 1.0f) << "rain stops at the target";

        proto::LevelEventPacket stop;
        stop.event = proto::LevelEventPacketEvent::StopRain;
        Inject(*r.session, stop);
        r.tick.TickGame(f, *r.loop);
        EXPECT_GT(r.rainLevel, 0.98f) << "rain falls toward a zero target";
        EXPECT_LT(r.rainLevel, 0.9901f);

        proto::LevelEventPacket thunder;
        thunder.event = proto::LevelEventPacketEvent::StartThunder;
        Inject(*r.session, thunder);
        r.tick.TickGame(f, *r.loop);
        EXPECT_GT(r.thunderLevel, 0.0099f) << "thunder steps toward its own target";
        EXPECT_LT(r.thunderLevel, 0.0101f);
    }

    TEST(Worldview, WeatherNeedsASession) {
        Rig r;
        proto::LevelEventPacket rain;
        rain.event = proto::LevelEventPacketEvent::StartRain;
        Inject(*r.session, rain);
        FrameContext f = r.Frame(0.05f, false);
        r.tick.TickGame(f, *r.loop);
        EXPECT_EQ(r.rainLevel, 0.0f) << "weather is frozen without a live session";
    }

    TEST(Worldview, PlayerView) {
        for (const auto version : {java::Version::Release189, java::Version::Release1122}) {
            Rig r;
            r.session = std::make_unique<java::GameSession>(version);
            r.options.hand.showOffhand = false;
            r.player.Equipped().armor[1].name = "minecraft:elytra";
            r.player.Equipped().offhand.name = "minecraft:shield";
            FrameContext f = r.Frame(0.05f, true);
            std::optional<entity::Entity> doll;
            r.playerView.update(f, 7, doll);
            ASSERT_TRUE(f.self) << "one update shows the player, the hand and the doll";
            EXPECT_TRUE(f.fpSelf);
            ASSERT_TRUE(doll);
            EXPECT_EQ(f.self->armor[1], "minecraft:elytra")
                << "the shown player wears its equipment and swings";
            EXPECT_EQ(f.self->swingSerial, 7);
            EXPECT_EQ(f.self->offHand.empty(), (version == java::Version::Release189))
                << "the off hand shows in versions that have one";
            EXPECT_FALSE(f.self->Has(entity::flag::Onfire)) << "a player that does not burn shows no fire";
            EXPECT_NE(doll->runtimeId, f.self->runtimeId) << "the doll keeps its own pose history";
        }
    }

    TEST(Worldview, BurningPlayer) {
        Rig r;
        FrameContext f = r.Frame(0.05f, false);
        f.preview.burning = true;
        std::optional<entity::Entity> doll;
        r.playerView.update(f, 0, doll);
        EXPECT_TRUE(f.self->Has(entity::flag::Onfire)) << "a burning player shows its fire";
    }
}
