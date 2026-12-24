#include "client/features/replay/Studio.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "InteractionFixture.hpp"
#include "SelfTestGlobals.hpp"
#include "TestEnvironment.hpp"
#include "client/systems/replay/JavaSessionCache.hpp"
#include "client/systems/replay/ReplayFormat.hpp"
#include "network/java/JavaChunks.hpp"
#include "util/SimClock.hpp"
#include "world/level/block/BlockData.hpp"

#include "protocol/Packets.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cstring>
#include <thread>

namespace {
    using namespace perlin;

    class FakeHost final : public replay::Host {
    public:
        int width = 1280, height = 720;
        bool running = true, loadingDone = true, pauseOpen = false;
        std::vector<std::string> events;
        std::string failure;
        bool cursorCaptured = false;

        void FramebufferSize(int& w, int& h) override {
            w = width;
            h = height;
        }
        void SetCursorCaptured(bool captured) override {
            cursorCaptured = captured;
        }
        void OpenUrl(const std::string& url) override {
            events.push_back("OpenUrl:" + url);
        }
        bool Running() const override {
            return running;
        }
        void SetStatusHint(const std::string& text) override {
            events.push_back("Status:" + text);
        }
        bool LoadingDone() const override {
            return loadingDone;
        }
        void ResetLoading() override {
            events.push_back("ResetLoading");
        }
        bool PauseOpen() const override {
            return pauseOpen;
        }
        void UpdatePause(ui::Hud&, GameSession*, int, int) override {}
        void OpenPauseOptions(std::chrono::steady_clock::time_point) override {}
        void ClosePause() override {
            events.push_back("ClosePause");
        }
        void DeactivateTitle() override {
            events.push_back("DeactivateTitle");
        }
        void ReportOpenFailure(const std::string& message) override {
            failure = message;
            events.push_back("OpenFailure");
        }
        void ReturnToReplayList(ui::Hud&) override {
            events.push_back("ReturnToReplayList");
        }
        int Count(const std::string& e) const {
            return static_cast<int>(std::count(events.begin(), events.end(), e));
        }
    };

    struct Rig {
        Options options;
        Input input;
        InputManager inputManager{input, options};
        Camera camera;
        LocalPlayer player;
        ui::ChatLog chat;
        uint64_t ticks = 0;
        entity::EntityRenderer entityRenderer{test::G().uiAssets, test::G().mcFont, test::G().blockRegistry,
                                              test::G().serverPacks, test::G().materials};
        audio::AudioEngine engine;
        audio::SoundSystem sounds{engine};
        std::unique_ptr<LevelRenderer> levelRenderer;
        std::unique_ptr<RenderContext> renderer;
        std::unique_ptr<ui::Hud> hud;
        const Level* particleLevel = reinterpret_cast<const Level*>(1);
        std::unique_ptr<GameSession> session = std::make_unique<bedrock::GameSession>();
        std::vector<std::unique_ptr<GameSession>> retired;
        std::atomic<bool> sessionReady{true};
        std::atomic<uint64_t> connectGeneration{0};
        replay::ReplayController controller;
        FakeHost host;
        replay::Studio studio{replay::Studio::Deps{options,
                                                   test::G().uiAssets,
                                                   test::G().serverPacks,
                                                   input,
                                                   inputManager,
                                                   camera,
                                                   player,
                                                   chat,
                                                   ticks,
                                                   entityRenderer,
                                                   sounds,
                                                   levelRenderer,
                                                   renderer,
                                                   hud,
                                                   particleLevel,
                                                   session,
                                                   retired,
                                                   sessionReady,
                                                   connectGeneration,
                                                   controller,
                                                   host}};
    };

    std::string MakeReplay(const std::string& dir, const std::string& name, int steps) {
        std::filesystem::create_directories(dir + "/work");
        replay::Metadata meta;
        meta.name = name;
        meta.server = "127.0.0.1:19132";
        meta.startPose = {1, 2, 3, 4, 5, true};
        replay::Recorder rec;
        std::string error;
        if (!rec.Start(dir + "/work", meta, {}, error))
            return {};
        for (int i = 0; i < steps; i++) {
            // The test only needs timestamped payloads. These are not complete chat messages.
            rec.Push(replay::Dir::ToClient, proto::TextPacket::kId,
                     std::vector<uint8_t>(3, static_cast<uint8_t>(i)));
            std::vector<uint8_t> input(32, 0);
            const float pose[5] = {10, 20, static_cast<float>(30 + i), 40, 50};
            std::memcpy(input.data(), pose, sizeof pose);
            rec.Push(replay::Dir::ToServer, proto::PlayerAuthInputPacket::kId, input);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        const std::string file = dir + "/" + name + ".perlinreplay";
        if (!rec.Stop(file, {}, error))
            return {};
        return file;
    }

    // Plays the part of a Java server for a session whose packets are being recorded.
    struct JavaServer {
        java::Version version;
        java::GameSession session;
        replay::ReplayController recorder;

        explicit JavaServer(java::Version v) : version(v), session(v) {
            session.BeginReplay("Steve", "00000000-0000-0000-0000-000000000001", 1);
            session.Observers().SetRecordTap(
                recorder.NewSessionTap(std::make_unique<replay::JavaSessionCache>(version)));
        }
        bool Old() const {
            return version == java::Version::Release189;
        }
        void Send(uint32_t id189, uint32_t id1122, const java::Writer& body) {
            session.InjectIncoming(Old() ? id189 : id1122, body.bytes);
        }
        void Join() {
            java::Writer p;
            p.U32(1);
            p.U8(0);
            Old() ? p.U8(0) : p.U32(0);
            p.U8(1);
            p.U8(20);
            p.String("default");
            p.U8(0);
            Send(0x01, 0x23, p);
        }
        void Respawn(int dimension) {
            java::Writer p;
            p.U32(static_cast<uint32_t>(dimension));
            p.U8(1);
            p.U8(0);
            p.String("default");
            Send(0x07, 0x35, p);
        }
        void Position(double x, double y, double z) {
            java::Writer p;
            for (const double value : {x, y, z})
                p.F64(value);
            p.F32(0);
            p.F32(0);
            p.U8(0);
            if (!Old())
                p.Var(1);
            Send(0x08, 0x2f, p);
        }
        // Stone from y 64 to 79.
        void Column(bool sky) {
            constexpr uint16_t mask = 1 << 4, stone = 1 << 4;
            java::Writer data;
            if (Old()) {
                for (int i = 0; i < 4096; ++i) {
                    data.U8(static_cast<uint8_t>(stone));
                    data.U8(stone >> 8);
                }
            } else {
                data.U8(4);
                data.Var(1);
                data.Var(stone);
                data.Var(256);
                for (int i = 0; i < 256; ++i)
                    data.U64(0);
            }
            for (int i = 0; i < (sky ? 4096 : 2048) + 256; ++i)
                data.U8(0);
            java::Writer p;
            p.U32(0);
            p.U32(0);
            p.U8(1);
            Old() ? p.U16(mask) : p.Var(mask);
            p.Array(data.bytes);
            if (!Old())
                p.Var(0);
            Send(0x21, 0x20, p);
        }
        void Block(int x, int y, int z, uint32_t state) {
            java::Writer p;
            p.Position(x, y, z);
            p.Var(state);
            Send(0x23, 0x0b, p);
        }
        void ListPlayer(const char* name) {
            java::Writer p;
            p.Var(0);
            p.Var(1);
            for (int i = 0; i < 16; ++i)
                p.U8(9);
            p.String(name);
            p.Var(0);
            p.Var(0);
            p.Var(20);
            p.U8(0);
            Send(0x38, 0x2e, p);
        }
        void SpawnPlayer(uint32_t id, double x, double y, double z) {
            java::Writer p;
            p.Var(id);
            for (int i = 0; i < 16; ++i)
                p.U8(9);
            for (const double value : {x, y, z})
                Old() ? p.U32(static_cast<uint32_t>(static_cast<int32_t>(value * 32))) : p.F64(value);
            p.U8(0);
            p.U8(0);
            if (Old())
                p.U16(0);
            p.U8(Old() ? 127 : 255);
            Send(0x0c, 0x05, p);
        }
        void Move(uint32_t id, double x) {
            java::Writer p;
            p.Var(id);
            for (const double value : {x, 0.0, 0.0})
                Old() ? p.U8(static_cast<uint8_t>(static_cast<int8_t>(value * 32)))
                      : p.U16(static_cast<uint16_t>(static_cast<int16_t>(value * 4096)));
            p.U8(1);
            Send(0x15, 0x26, p);
        }
        void Health(float health) {
            java::Writer p;
            p.F32(health);
            p.Var(18);
            p.F32(1);
            Send(0x06, 0x41, p);
        }
    };

    std::optional<uint16_t> JavaBlock(GameSession& session, int x, int y, int z) {
        return session.NetLevel().GetJavaBlock(x, y, z);
    }

    void CheckJavaReplay(java::Version version) {
        JavaServer server(version);
        EXPECT_EQ(server.session.gameEdition(), SessionEdition::Java)
            << "a Java replay session needs no connection";
        EXPECT_TRUE(server.session.Observers().replayMode);
        server.Join();
        server.Position(8, 80, 8);
        server.Column(true);
        server.ListPlayer("Alex");
        server.SpawnPlayer(7, 4, 80, 4);
        server.Move(7, 1);
        server.Block(3, 70, 3, 0);
        server.Health(13);
        EXPECT_NE(JavaBlock(server.session, 4, 70, 4).value_or(0), 0) << "the test server built its world";
        {
            test::InteractionRig hands;
            hands.replaying = true;
            java::Writer dig;
            dig.U8(0);
            dig.Position(4, 70, 4);
            dig.U8(1);
            server.session.InjectClientPacket(0x07, dig.bytes);
            FrameContext frame;
            frame.live = &server.session;
            auto view = hands.View(false);
            const auto& crack = hands.interactionPlayer.localCrack;
            hands.interactionPlayer.UpdateGameInput(frame, view);
            EXPECT_FALSE(crack.active) << "a block is intact when its break starts";
            view.playedSeconds = 1;
            hands.interactionPlayer.UpdateGameInput(frame, view);
            EXPECT_TRUE(crack.active) << "a block mined in a Java replay cracks as the replay plays";
            EXPECT_EQ(crack.x, 4);
            EXPECT_EQ(crack.y, 70);
            EXPECT_EQ(crack.z, 4);
        }

        replay::ReplayController::LiveInfo info;
        info.playerName = "Steve";
        info.playerUuid = server.session.Connection().playerUuid;
        info.protocol = static_cast<int>(version);
        info.java = true;
        info.runtimeId = 1;
        std::string error, file;
        EXPECT_TRUE(server.recorder.StartRecording(info, "test", error)) << "a Java session can be recorded";
        movement::MoveInput input;
        input.position[0] = input.position[2] = 8;
        input.position[1] = 80;
        input.yaw = 45;
        EXPECT_TRUE(server.session.Actions().SendMove(input)) << "the recorded player moves and swings";
        EXPECT_TRUE(server.session.Actions().SendSwingArm());
        const auto middle = server.recorder.RecordingMs();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        // Another dimension has its own world, which the replay has to keep when it goes back.
        server.Respawn(-1);
        server.Position(9, 81, 9);
        server.Column(false);
        server.Block(5, 70, 5, 0);
        while (server.recorder.RecordingMs() < 1300)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        server.Block(6, 70, 6, 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        EXPECT_TRUE(server.recorder.StopRecording(file, error)) << "a Java recording is saved";

        Rig r;
        r.studio.StartPlayback(file);
        EXPECT_TRUE(r.controller.Playing()) << "a Java recording opens as a Java session";
        EXPECT_TRUE(r.controller.Meta().Java());
        EXPECT_EQ(r.session->gameEdition(), SessionEdition::Java);
        const auto seek = [&](double ms) {
            r.controller.Seek(ms);
            for (int i = 0; i < 200 && (r.controller.SeekPending() || r.controller.NeedsRestart()); ++i)
                r.studio.Pump(0);
            EXPECT_FALSE(r.controller.SeekPending()) << "a seek in a Java replay finishes";
        };
        seek(middle);
        GameSession* s = r.session.get();
        EXPECT_TRUE(s->Loading().Initialized()) << "the state at the start places the player";
        EXPECT_EQ(s->Connection().playerUuid, server.session.Connection().playerUuid)
            << "the player keeps their identity";
        EXPECT_EQ(s->Player().vitals.health, 13.0f) << "the state at the start has the health";
        EXPECT_NE(JavaBlock(*s, 4, 70, 4).value_or(0), 0) << "the state at the start has the terrain";
        EXPECT_EQ(JavaBlock(*s, 3, 70, 3), std::optional<uint16_t>(0)) << "and the blocks changed before it";
        entity::Entity other;
        EXPECT_TRUE(s->Entities().Find(7, other)) << "and the players where they stood";
        EXPECT_TRUE(other.isPlayer);
        EXPECT_EQ(other.pos.x, 5);
        EXPECT_EQ(other.name, "Alex");
        std::vector<session::ReplayClientEvent> events;
        s->Observers().TakeReplayClientEvents(events);
        EXPECT_TRUE(std::ranges::any_of(events, [](const auto& event) {
            return event.kind == session::ReplayClientEvent::Kind::Swing;
        })) << "the swing is played back";
        const auto pose = r.controller.RecordedPose();
        EXPECT_TRUE(pose.known) << "the camera can follow the recorded player";
        EXPECT_EQ(pose.x, 8);
        EXPECT_EQ(pose.yaw, 45);

        seek(r.controller.DurationMs());
        s = r.session.get();
        EXPECT_FALSE(s->Entities().Find(7, other)) << "another dimension drops the players of the last one";
        EXPECT_EQ(JavaBlock(*s, 5, 70, 5), std::optional<uint16_t>(0))
            << "the end shows every change of the new world";
        EXPECT_EQ(JavaBlock(*s, 6, 70, 6), std::optional<uint16_t>(0));
        EXPECT_NE(JavaBlock(*s, 3, 70, 3).value_or(0), 0);

        seek(1100);
        s = r.session.get();
        EXPECT_EQ(JavaBlock(*s, 5, 70, 5), std::optional<uint16_t>(0))
            << "going back a little keeps the world and undoes later changes";
        EXPECT_NE(JavaBlock(*s, 6, 70, 6).value_or(0), 0);
        seek(0);
        s = r.session.get();
        EXPECT_EQ(JavaBlock(*s, 3, 70, 3), std::optional<uint16_t>(0))
            << "going back to the start restores the first world";
        EXPECT_NE(JavaBlock(*s, 5, 70, 5).value_or(0), 0);
        EXPECT_TRUE(s->Entities().Find(7, other));
        SimClock::ExitVirtual();
    }
}

namespace perlin::test {
    TEST(Studio, MissingReplay) {
        TempDataDir data;
        const std::string dir = data.Path().string();
        Rig r;
        r.studio.StartPlayback(dir + "/missing.perlinreplay");
        EXPECT_EQ(r.host.Count("OpenFailure"), 1) << "a missing replay is reported to the host";
        EXPECT_TRUE(r.host.failure.starts_with("Could not open the replay"))
            << "failure message names the problem";
        EXPECT_FALSE(r.controller.Playing()) << "a failed open leaves playback off";
        EXPECT_NE(r.session, nullptr) << "a failed open keeps the current session";
        EXPECT_TRUE(r.retired.empty());
        EXPECT_EQ(r.connectGeneration.load(), uint64_t{0})
            << "a failed open does not invalidate pending connections";
        EXPECT_EQ(r.host.Count("DeactivateTitle"), 0) << "a failed open keeps the title screen state";
    }

    TEST(Studio, IdleStudio) {
        Rig r;
        EXPECT_FALSE(r.studio.Exporting()) << "idle studio has no export or menu";
        EXPECT_FALSE(r.studio.MenuOpen());
        EXPECT_TRUE(r.studio.ShowsPlayers()) << "all entity categories are visible by default";
        EXPECT_TRUE(r.studio.ShowsEntities());
        EXPECT_TRUE(r.studio.ShowsNametags());
        EXPECT_FALSE(r.studio.FiltersEntities()) << "no entity filtering by default";
        EXPECT_FALSE(r.studio.HidesHud()) << "hud is not hidden outside playback";
        float ticks = 0;
        EXPECT_FALSE(r.studio.TimeOfDayAt(0.0, ticks)) << "no time-of-day override without a timeline";
        r.studio.Pump(0.05f);
        EXPECT_NE(r.session, nullptr) << "pumping without playback leaves the session alone";
        int w = 0, h = 0;
        r.studio.FramebufferSizeEffective(w, h);
        EXPECT_EQ(w, 1280) << "framebuffer size comes from the host when not exporting";
        EXPECT_EQ(h, 720);
    }

    TEST(Studio, StoppingWithoutARecording) {
        Rig r;
        r.studio.ToggleRecording(false);
        EXPECT_FALSE(r.controller.Recording()) << "stopping a recording that never started is harmless";
        r.studio.FinishRecording("test");
        EXPECT_FALSE(r.controller.Recording()) << "finishing without a recording is harmless";
    }

    TEST(Studio, PlaysAReplay) {
        TempDataDir data;
        const std::string dir = data.Path().string();
        const std::string file = MakeReplay(dir, "studio", 12);
        ASSERT_FALSE(file.empty()) << "test replay was written";
        {
            Rig r;
            GameSession* original = r.session.get();
            r.chat.AddMessage("Previous server", 1);
            r.studio.StartPlayback(file);
            EXPECT_TRUE(r.chat.RecentLines(1).empty()) << "a replay starts with a clean chat log";
            EXPECT_TRUE(r.controller.Playing()) << "a valid replay opens";
            EXPECT_TRUE(r.studio.EditorVisible()) << "playback opens the editor without a modal panel";
            EXPECT_FALSE(r.studio.MenuOpen());
            EXPECT_EQ(r.studio.GuiScaleOption(r.host.width, r.host.height),
                      ui::ReplayEditorScale(r.host.width, r.host.height))
                << "the visible editor uses its own GUI scale";
            EXPECT_EQ(r.host.failure, std::string()) << "a valid replay reports no failure";
            EXPECT_EQ(r.connectGeneration.load(), uint64_t{1})
                << "opening a replay invalidates pending connections";
            EXPECT_TRUE(r.sessionReady.load()) << "opening a replay installs a fresh ready session";
            EXPECT_NE(r.session.get(), original);
            EXPECT_EQ(r.particleLevel, nullptr) << "opening a replay drops the particle level";
            ASSERT_NE(r.session, nullptr) << "playback installs a replay session";
            EXPECT_NE(r.session.get(), original);
            EXPECT_TRUE(r.session->Observers().replayMode);
            EXPECT_EQ(r.retired.size(), size_t{1}) << "the previous session is retired";
            EXPECT_EQ(r.host.Count("DeactivateTitle"), 1) << "title screen is deactivated";
            EXPECT_EQ(r.host.Count("ResetLoading"), 1) << "loading state is reset for the new world";
            EXPECT_EQ(r.controller.cameraMode, replay::CameraMode::Free) << "playback starts in free camera";
            EXPECT_EQ(r.controller.TimeMs(), 0.0) << "playback starts at the beginning";

            r.host.loadingDone = false;
            r.studio.Pump(0.5f);
            EXPECT_EQ(r.controller.TimeMs(), 0.0) << "playback waits while the world is still loading";
            r.host.loadingDone = true;
            r.studio.Pump(0.1f);
            EXPECT_TRUE(r.controller.Paused()) << "editor opens paused";
            EXPECT_EQ(r.controller.TimeMs(), 0.0);
            r.controller.SetPaused(false);
            r.studio.Pump(0.1f);
            EXPECT_GT(r.controller.TimeMs(), 0.0) << "playback advances once loading is done";
            const double first = r.controller.TimeMs();
            r.studio.Pump(0.1f);
            EXPECT_GT(r.controller.TimeMs(), first) << "playback keeps advancing";
            for (int i = 0; i < 40; i++)
                r.studio.Pump(0.1f);
            EXPECT_TRUE(r.controller.AtEnd()) << "playback stops at the end of the recording";

            r.controller.Seek(0);
            r.studio.Pump(0.0f);
            EXPECT_EQ(r.retired.size(), size_t{2}) << "seeking restarts the session and retires the old one";
            ASSERT_TRUE(r.session) << "the restarted session is still a replay session";
            EXPECT_TRUE(r.session->Observers().replayMode);
            EXPECT_LE(r.controller.TimeMs(), 100.0) << "seeking moves the playhead to the start";

            r.studio.FinishRecording("test");
            r.hud = std::make_unique<ui::Hud>();
            r.input.OnKeyDown(Key::Escape);
            r.inputManager.Poll();
            r.studio.UpdateScreen(*r.hud, r.session.get(), r.host.width, r.host.height);
            EXPECT_FALSE(r.controller.Playing()) << "Escape closes the replay editor";
            EXPECT_FALSE(r.studio.EditorVisible());
            EXPECT_FALSE(SimClock::IsVirtual()) << "leaving Studio restores the real clock";
            EXPECT_EQ(r.host.Count("ReturnToReplayList"), 1) << "Escape returns to the replay list once";
        }
    }

    TEST(Studio, LoadsTheSavedTimeline) {
        TempDataDir data;
        const std::string dir = data.Path().string();
        const std::string file = MakeReplay(dir, "studio", 12);
        ASSERT_FALSE(file.empty());
        replay::Timeline timeline;
        timeline.SetTimeOfDay({0.0, 6000.0f, replay::Interp::Linear});
        timeline.SetTimeOfDay({1000.0, 18000.0f, replay::Interp::Linear});
        timeline.SetSpeed({0.0, 2.0f, replay::Interp::Linear});
        {
            replay::ReplayController writer;
            std::string error;
            EXPECT_TRUE(writer.Open(file, error)) << "replay can be reopened to attach a timeline";
            EXPECT_TRUE(writer.SaveArchiveFile("editor.json", timeline.ToJson(), error))
                << "timeline saved into the replay";
            writer.Close();
        }
        Rig r;
        r.studio.StartPlayback(file);
        float noon = 0;
        EXPECT_TRUE(r.studio.TimeOfDayAt(500.0, noon)) << "a saved timeline is loaded with the replay";
        EXPECT_GT(noon, 11000.0f) << "time of day interpolates between keyframes";
        EXPECT_LT(noon, 13000.0f);
        float before = 0;
        EXPECT_TRUE(r.studio.TimeOfDayAt(0.0, before)) << "first keyframe value at its time";
        EXPECT_EQ(before, 6000.0f);
        SimClock::ExitVirtual();
    }

    TEST(Studio, JavaReplays) {
        LoadBlockData();
        for (const auto version : {java::Version::Release189, java::Version::Release1122})
            CheckJavaReplay(version);
    }
}
