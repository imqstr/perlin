#include "client/systems/config/UiExperiments.hpp"
#include "client/systems/config/Options.hpp"
#include "client/systems/input/Input.hpp"
#include "client/systems/input/InputManager.hpp"

#include "util/EnvVar.hpp"
#include "util/Paths.hpp"
#include "util/FileIo.hpp"
#include <chrono>
#include <filesystem>
#include <cstdio>
#include <utility>

using namespace perlin;

static int failures = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                          \
            failures++;                                                                                      \
        }                                                                                                    \
    } while (0)

namespace {
    void CheckDeviceCodeBounds() {
        Input input;
        input.OnKeyDown(0x141);
        CHECK(input.IsKeyDown('A'));
        input.OnKeyUp('A');
        CHECK(!input.IsKeyDown(0x141));

        input.OnMouseDown(7);
        CHECK(input.IsMouseDown(7) && input.IsMouseDown(15));
        input.OnMouseUp(15);
        CHECK(input.IsMouseDown(7));
        input.OnMouseUp(7);
        CHECK(!input.IsMouseDown(7));
        input.OnMouseDown(8);
        CHECK(!input.IsMouseDown(Mouse::Left));

        input.OnPadDown(63);
        CHECK(input.IsPadDown(63));
        input.OnPadUp(-1);
        CHECK(input.IsPadDown(63) && !input.IsPadDown(-1));
        input.OnPadDown(64);
        CHECK(!input.IsPadDown(64) && !input.IsPadDown(0));

        InputEvent event;
        for (const auto& [type, code] :
             {std::pair{InputEvent::KeyDown, 0x141}, std::pair{InputEvent::KeyUp, int('A')},
              std::pair{InputEvent::MouseDown, 7}, std::pair{InputEvent::MouseUp, 7},
              std::pair{InputEvent::PadDown, 63}}) {
            CHECK(input.events.try_dequeue(event) && event.type == type && event.key == code);
        }
        CHECK(!input.events.try_dequeue(event));
    }

    struct Frame {
        bool press = false;
        bool repeat = false;
    };

    Frame SampleUseButton(const InputManager& manager) {
        const bool pressed = manager.Pressed(Action::Use);
        return {pressed, manager.IsDown(Action::Use) && !pressed};
    }

    void CheckPasteModifiers() {
        // Release the modifier before polling, as can happen with a quick paste.
        for (int modifier : {Key::Control, Key::LeftWin, Key::RightWin}) {
            Input input;
            Options options;
            InputManager manager(input, options);
            input.SetTextMode(true);
            input.OnKeyDown(modifier);
            input.OnKeyDown('V');
            input.OnKeyUp('V');
            input.OnKeyUp(modifier);
            input.OnKeyDown('V');
            manager.Poll();
            const auto typed = manager.TakeTyped();
            CHECK(typed.size() == 3);
            if (typed.size() == 3) {
#ifdef __APPLE__
                CHECK(typed[1].ctrl);
#else
                CHECK(typed[1].ctrl == (modifier == Key::Control));
#endif
                CHECK(typed[1].key == 'V' && !typed[1].character);
                CHECK(!typed[2].ctrl);
            }
        }
    }

#ifndef PERLIN_UWP
    bool CheckOptionPersistence() {
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() /
                          ("perlin-emote-settings-" +
                           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(root) || !env::Set("PERLIN_DATA_DIR", root.string()) ||
            fs::path(paths::DataDir()) != root)
            return false;
        auto options = Options::Load();
        CHECK(options.renderingStyle == "java" && !options.BedrockLighting());
        options.renderingStyle = "bedrock";
        options.Save();
        const auto styled = Options::Load();
        CHECK(styled.BedrockRendering() && styled.BedrockLighting() && styled.lightingStyle == "java");
        CHECK(!options.ActiveBetterGrass());
        options.ActiveBetterGrass() = true;
        options.ActiveLightingStyle() = "java";
        CHECK(!options.BedrockLighting());
        options.renderingStyle = "java";
        CHECK(!options.ActiveBetterGrass());
        options.ActiveLightingStyle() = "bedrock";
        options.Save();
        auto profiles = Options::Load();
        CHECK(profiles.BedrockLighting() && !profiles.ActiveBetterGrass());
        profiles.renderingStyle = "bedrock";
        CHECK(!profiles.BedrockLighting() && profiles.ActiveBetterGrass());
        options.ActiveLightingStyle() = "java";
        {
            Options exporting = options;
            exporting.savedShaderPack = std::exchange(exporting.shaderPack, "for the export");
            exporting.savedSceneDistance = std::exchange(exporting.renderDistance, 32);
            exporting.Save();
            const auto kept = Options::Load();
            CHECK(kept.shaderPack == options.shaderPack && kept.renderDistance == options.renderDistance);
        }
        CHECK(options.emotePages[0][0] == emotes::Id::Wave);
        options.SetKey(Action::Jump, {});
        options.SetKey(Action::Attack, {});
        options.SetPadKey(Action::Jump, {});
        options.Save();
        const auto loaded = Options::Load();
        CHECK(!loaded.BedrockRendering() && !loaded.BedrockLighting());
        CHECK(loaded.GetKey(Action::Jump).device == Binding::Device::None);
        CHECK(loaded.GetKey(Action::Attack).device == Binding::Device::None);
        CHECK(loaded.GetPadKey(Action::Jump).device == Binding::Device::None);
        options.emotePages = {};
        options.emotePages[0][7] = emotes::Id::Wave;
        options.emotePages.back()[3] = emotes::Id::Robot;
        options.Save();
        CHECK(Options::Load().emotePages == options.emotePages);
        options.emotePages = {};
        options.Save();
        CHECK(Options::Load().emotePages == options.emotePages);
        const auto mainFile = root / "options.json";
        const auto staging = root / "options.json.tmp";
        const auto defaults = Options{};
        CHECK(file::Write(mainFile, R"({"lightingStyle":"bedrock"})"));
        const auto legacy = Options::Load();
        CHECK(legacy.renderingStyle == "java" && legacy.BedrockLighting());
        CHECK(file::Write(mainFile, R"({"renderingStyle":"unknown"})"));
        CHECK(Options::Load().renderingStyle == "java");
        CHECK(file::Write(mainFile, R"({"language":"fr_FR","unknownOption":1})"));
        const auto partial = Options::Load();
        CHECK(partial.language == "fr_FR");
        CHECK(partial.fov == defaults.fov);
        CHECK(partial.mouseSensitivity == defaults.mouseSensitivity);
#ifndef PERLIN_MOBILE
        CHECK(partial.resourcePackDir == (root / "resourcepacks").string());
#endif
        CHECK(file::Write(staging, R"({"language":"de_DE","fov":81})"));
        CHECK(Options::Load().language == "fr_FR");
        CHECK(file::Write(mainFile, R"({"language":"es_ES","mouseSensitivity":1.5,"fov":32,)"));
        const auto recovered = Options::Load();
        CHECK(recovered.language == "de_DE" && recovered.fov == 81);
        CHECK(recovered.mouseSensitivity == defaults.mouseSensitivity);
        fs::remove(mainFile);
        CHECK(Options::Load().fov == 81);
        CHECK(file::Write(staging, R"({"fov":31,)"));
        CHECK(Options::Load().fov == defaults.fov);
        // A failed replace must leave the destination untouched.
        CHECK(fs::create_directory(mainFile));
        options.Save();
        CHECK(fs::is_directory(mainFile));
        CHECK(!fs::exists(staging));
        fs::remove_all(root);
        return true;
    }
#endif

    void CheckTextModeBindings() {
        Input input;
        Options options;
        InputManager manager(input, options);
        input.OnKeyDown('B');
        manager.Poll();
        CHECK(manager.Pressed(Action::Emotes));
        input.SetTextMode(true);
        input.OnKeyRepeat('B');
        input.OnKeyUp('B');
        input.OnKeyDown('1');
        input.OnKeyUp('1');
        manager.Poll();
        CHECK(!manager.Pressed(Action::Emotes) && !manager.Pressed(Action::Hotbar1));
        const auto typed = manager.TakeTyped();
        CHECK(typed.size() == 2 && typed[0].repeat && !typed[1].repeat && typed[1].key == '1');
        input.SetTextMode(false);
        options.SetKey(Action::Emotes, Binding::KeyboardKey('G'));
        input.OnKeyDown('G');
        manager.Poll();
        CHECK(manager.Pressed(Action::Emotes));
    }

    void CheckDropModifiers() {
        Input input;
        Options options;
        options.SetKey(Action::Sprint, Binding::KeyboardKey('R'));
        InputManager manager(input, options);
        const int drop = options.GetKey(Action::Drop).code;
        input.OnKeyDown(Key::Control);
        input.OnKeyDown(drop);
        input.OnKeyUp(drop);
        input.OnKeyUp(Key::Control);
        manager.Poll();
        CHECK(manager.PressedWithControl(Action::Drop));
        input.OnKeyDown('R');
        input.OnKeyDown(drop);
        manager.Poll();
        CHECK(manager.Pressed(Action::Drop) && !manager.PressedWithControl(Action::Drop));
        input.ReleaseAll();
        input.SetTextMode(true);
        input.OnKeyDown(Key::Control);
        input.OnKeyDown(drop);
        input.OnKeyUp(drop);
        input.OnKeyUp(Key::Control);
        manager.Poll();
        const auto typed = manager.TakeTyped();
        CHECK(typed.size() >= 2 && typed[1].ctrl);
    }

    void CheckMenuPointerEvents() {
        Input input;
        Options options;
        InputManager manager(input, options);
        input.SetTextMode(true);
        input.OnMouseMove(90, 70);
        input.OnMouseDown(Mouse::Left);
        manager.Poll({}, [](float x, float y) {
            return x == 90 && y == 70;
        });
        CHECK(!input.IsMouseDown(Mouse::Left));
        CHECK(!input.MenuPrimaryDown());
        CHECK(manager.TakeGuiButtons().empty());
        input.OnMouseUp(Mouse::Left);
        manager.Poll();
        CHECK(manager.TakeGuiButtons().empty());
        input.OnMouseMove(12, 34);
        input.OnKeyDown(Key::Shift);
        input.OnMouseDown(Mouse::Left);
        input.OnMouseMove(56, 78);
        input.OnKeyUp(Key::Shift);
        input.OnMouseUp(Mouse::Left);
        input.OnMouseDown(Mouse::Right);
        input.OnMouseUp(Mouse::Right);
        manager.Poll();
        CHECK(!input.IsMouseDown(Mouse::Left));
        CHECK(input.MenuPrimaryDown() == ui::UiExperiments());
        auto events = manager.TakeGuiButtons();
        CHECK(events.size() == 5);
        if (events.size() == 5) {
            CHECK(events[0].type == InputEvent::MouseDown && events[0].shift && events[0].x == 12);
            CHECK(events[1].type == InputEvent::MouseMove && events[1].x == 56);
            CHECK(events[2].type == InputEvent::MouseUp && !events[2].shift);
            CHECK(events[3].key == Mouse::Right && events[4].type == InputEvent::MouseUp);
        }
        CHECK(manager.TakeGuiButtons().empty());
        manager.Poll();
        CHECK(!input.MenuPrimaryDown());
        input.RequestFocusPause();
        input.ReleaseAll();
        manager.Poll();
        CHECK(input.FocusPausePending() && input.TakeFocusPause() && !input.TakeFocusPause());
    }

    void CheckUseButtonPolling() {
        {
            Input input;
            Options options;
            InputManager manager(input, options);
            manager.Poll();
            input.OnMouseDown(Mouse::Right);
            const Frame clickedAfterPoll = SampleUseButton(manager);
            CHECK(!clickedAfterPoll.press && !clickedAfterPoll.repeat);
            manager.Poll();
            const Frame next = SampleUseButton(manager);
            CHECK(next.press && !next.repeat);
            manager.Poll();
            const Frame held = SampleUseButton(manager);
            CHECK(!held.press && held.repeat);
            input.OnMouseUp(Mouse::Right);
            CHECK(!manager.IsDown(Action::Use));
            manager.Poll();
            CHECK(!manager.IsDown(Action::Use) && !manager.Pressed(Action::Use));
        }
        {
            Input input;
            Options options;
            InputManager manager(input, options);
            int presses = 0, repeats = 0;
            for (int frame = 0; frame < 6; frame++) {
                manager.Poll();
                if (frame == 2)
                    input.OnMouseDown(Mouse::Right);
                if (frame == 5)
                    input.OnMouseUp(Mouse::Right);
                const Frame f = SampleUseButton(manager);
                presses += f.press;
                repeats += f.repeat;
            }
            CHECK(presses == 1);
            CHECK(repeats == 1);
        }
        {
            Input input;
            Options options;
            InputManager manager(input, options);
            input.OnMouseDown(Mouse::Right);
            input.OnMouseUp(Mouse::Right);
            manager.Poll();
            CHECK(manager.Pressed(Action::Use) && !manager.IsDown(Action::Use));
        }
        {
            Input input;
            Options options;
            InputManager manager(input, options);
            input.OnMouseDown(Mouse::Right);
            manager.Poll();
            CHECK(manager.IsDown(Action::Use));
            input.ReleaseAll();
            manager.Poll();
            CHECK(!manager.IsDown(Action::Use));
            input.OnMouseDown(Mouse::Right);
            CHECK(!manager.IsDown(Action::Use));
            manager.Poll();
            CHECK(manager.Pressed(Action::Use) && manager.IsDown(Action::Use));
        }
    }

    void CheckAttackPolling() {
        Input input;
        Options options;
        InputManager manager(input, options);
        input.OnMouseDown(Mouse::Left);
        CHECK(!manager.IsDown(Action::Attack));
        manager.Poll();
        CHECK(manager.Pressed(Action::Attack) && manager.IsDown(Action::Attack));
        input.OnKeyDown(options.GetKey(Action::Forward).code);
        CHECK(manager.IsDown(Action::Forward));
    }

    void CheckMouseFilters() {
        Input input;
        Options options;
        InputManager manager(input, options);
        input.SetCaptured(true);
        int downs = 0, ups = 0;
        auto filter = [&](int button, bool down, float, float) {
            CHECK(button == Mouse::Left);
            if (down)
                ++downs;
            else
                ++ups;
            return true; // only the down edge is cancellable
        };
        for (int i = 0; i < 3; ++i) {
            input.OnMouseDown(Mouse::Left);
            input.OnMouseDown(Mouse::Left); // duplicate backend notification
            input.OnMouseUp(Mouse::Left);
        }
        manager.Poll(filter);
        CHECK(downs == 3 && ups == 3);
        CHECK(!manager.Pressed(Action::Attack) && !manager.IsDown(Action::Attack));
        input.OnMouseDown(Mouse::Left);
        manager.Poll(filter);
        manager.Poll();
        CHECK(downs == 4 && !manager.IsDown(Action::Attack));
        input.OnMouseUp(Mouse::Left);
        manager.Poll(filter);
        input.OnMouseDown(Mouse::Left);
        manager.Poll([](int, bool, float, float) {
            return false;
        });
        CHECK(manager.Pressed(Action::Attack) && manager.IsDown(Action::Attack));
        input.OnMouseUp(Mouse::Left);
        manager.Poll(filter);
        const int before = downs;
        input.OnMouseDown(Mouse::Left, false);
        manager.Poll(filter);
        CHECK(downs == before && manager.Pressed(Action::Attack));
        input.OnMouseUp(Mouse::Left, false);
        manager.Poll();
        input.SetCaptured(false);
        input.OnMouseDown(Mouse::Left);
        manager.Poll(filter);
        CHECK(downs == before); // ordinary menus are not intercepted
        input.OnMouseUp(Mouse::Left);
        manager.Poll();
        input.SetCaptured(true);
        manager.SetPluginGrab(true, false);
        input.OnMouseDown(Mouse::Left);
        manager.Poll(filter);
        CHECK(downs == before && !manager.Pressed(Action::Attack));
        CHECK(manager.TakePluginInput().size() == 1);
    }

    void CheckInjectedSprint() {
        Input input;
        Options options;
        InputManager manager(input, options);
        CHECK(!manager.InjectedDown(Action::Sprint));
        input.OnKeyDown(options.GetKey(Action::Sprint).code);
        CHECK(!manager.InjectedDown(Action::Sprint));
        manager.Hold(Action::Sprint, std::chrono::steady_clock::now() + std::chrono::seconds(1));
        CHECK(manager.InjectedDown(Action::Sprint));
        manager.SetModFreeze(true);
        CHECK(!manager.InjectedDown(Action::Sprint));
        manager.SetModFreeze(false);
        manager.SetBlocked(true);
        CHECK(!manager.InjectedDown(Action::Sprint));
        manager.SetBlocked(false);
        manager.Hold(Action::Sprint, {});
        CHECK(!manager.InjectedDown(Action::Sprint));
    }
}

int main() {
    CheckDeviceCodeBounds();
    CheckPasteModifiers();
#ifndef PERLIN_UWP
    if (!CheckOptionPersistence())
        return 1;
#endif
    CheckTextModeBindings();
    CheckDropModifiers();
    CheckMenuPointerEvents();
    CheckUseButtonPolling();
    CheckAttackPolling();
    CheckMouseFilters();
    CheckInjectedSprint();

    std::printf(failures ? "%d FAILED\n" : "input press self-tests passed\n", failures);
    return failures ? 1 : 0;
}
