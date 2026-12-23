#include "client/systems/input/TouchControls.hpp"
#include "client/systems/input/Input.hpp"
#include <cstdlib>
#include <iostream>
#include <chrono>
#include <thread>
using namespace perlin;
static void Check(bool ok, const char* why) {
    if (!ok) {
        std::cerr << why << '\n';
        std::exit(1);
    }
}

static void CheckPadCorners() {
    TouchControls controls;
    Input input;
    controls.SetViewport(1000, 1000);
    controls.SetState(TouchState{});
    input.SetCaptured(true);
    controls.Update(input);

    // Only the upper corners combine strafing with forward movement.
    auto checkCorner = [&](float x, float y, bool left, bool forward) {
        controls.FingerDown(input, 1, x, y);
        controls.Update(input);
        Check(input.IsKeyDown('A') == left && input.IsKeyDown('D') == !left,
              "wrong strafe direction at D-pad corner");
        Check(input.IsKeyDown('W') == forward && !input.IsKeyDown('S'),
              "wrong longitudinal movement at D-pad corner");
        controls.FingerUp(input, 1, x, y);
        controls.Update(input);
    };
    checkCorner(100, 665, true, true);
    checkCorner(330, 665, false, true);
    checkCorner(100, 860, true, false);
    checkCorner(330, 860, false, false);
}

static void CheckEditorTools() {
    TouchControls controls;
    Input input;
    TouchState state;
    state.interaction = 1;
    state.dpad = false;
    state.editing = true;
    controls.SetViewport(1000, 1000);
    controls.SetState(state);
    controls.Update(input);
    auto tap = [&](float x, float y) {
        controls.FingerDown(input, 1, x, y);
        controls.FingerUp(input, 1, x, y);
    };
    tap(860, 830); // Jump
    tap(236, 500); // Enlarge
    tap(388, 500); // Hide
    tap(804, 500); // Done
    std::map<std::string, TouchPlace> edited;
    Check(controls.TakeEditResult(edited) && edited.contains("jump"), "missing edited jump button");
    Check(edited.at("jump").hidden && edited.at("jump").scale == 1.12f, "editor lost visibility or scale");

    state.layout = edited;
    state.editing = false;
    controls.SetState(state);
    state.editing = true;
    controls.SetState(state);
    controls.Update(input);
    tap(596, 500); // Reset
    tap(804, 500);
    Check(controls.TakeEditResult(edited) && edited.empty(), "reset kept saved positions");
}

static void CheckRightShift() {
    Input input;
    input.OnKeyDown(Key::RightShift);
    Check(input.IsKeyDown(Key::RightShift) && input.IsKeyDown(Key::Shift), "right shift is not a shift");
    InputEvent event;
    Check(input.events.try_dequeue(event) && event.key == Key::RightShift,
          "right shift does not come before the shared shift");
    Check(input.events.try_dequeue(event) && event.key == Key::Shift, "right shift hides the shared shift");
    input.OnKeyUp(Key::RightShift);
    Check(!input.IsKeyDown(Key::RightShift) && !input.IsKeyDown(Key::Shift), "right shift stays held");

    input.OnKeyDown(Key::Shift);
    Check(!input.IsKeyDown(Key::RightShift), "left shift counts as the right one");
}

static void CheckTouchAtlas() {
    touchlayout::TouchAtlas atlas;
    touchlayout::TouchAtlas::Region regions[9];
    std::vector<uint8_t> pixels(64 * 64 * 4);
    for (int i = 0; i < 9; ++i) {
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                auto* pixel = pixels.data() + (y * 64 + x) * 4;
                pixel[0] = i;
                pixel[1] = x;
                pixel[2] = y;
                pixel[3] = 127;
            }
        Check(atlas.Add(64, 64, pixels.data(), regions[i]), "touch atlas rejected a fitting icon");
    }
    touchlayout::TouchAtlas::Region extra;
    Check(!atlas.Add(65, 1, pixels.data(), extra), "oversized icon should stay standalone");
    Check(!atlas.Add(64, 64, pixels.data(), extra), "full atlas should reject another icon");
    for (int i = 0; i < 9; ++i) {
        const auto [left, top] = regions[i];
        for (int y = -1; y <= 64; ++y)
            for (int x = -1; x <= 64; ++x) {
                const auto* pixel = atlas.Data() + ((top + y) * atlas.side + left + x) * 4;
                Check(pixel[0] == i && pixel[1] == std::clamp(x, 0, 63) && pixel[2] == std::clamp(y, 0, 63) &&
                          pixel[3] == 127,
                      "touch icon or clamped border corrupted");
            }
    }
}

int main() {
    CheckRightShift();
    CheckTouchAtlas();
    CheckPadCorners();
    CheckEditorTools();
    TouchControls touch;
    Input input;
    TouchState state;
    {
        TouchControls controls;
        Input in;
        controls.SetViewport(1000, 1000);
        controls.SetState(state);
        controls.FingerDown(in, 1, 300, 300);
        controls.FingerUp(in, 1, 300, 300);
        controls.FingerDown(in, 2, 400, 300);
        Check(!in.IsMouseDown(Mouse::Left), "previous tap carried into a new menu gesture");
        controls.FingerUp(in, 2, 400, 300);
        InputEvent event;
        int presses = 0;
        while (in.events.try_dequeue(event))
            if (event.type == InputEvent::MouseDown)
                ++presses;
        Check(presses == 2, "rapid menu taps merged");
        in.SetCaptured(true);
        controls.FingerDown(in, 3, 222, 663);
        controls.Update(in);
        Check(!in.IsMouseDown(Mouse::Left) && in.IsKeyDown('W'), "first movement lost on gameplay entry");
        controls.FingerUp(in, 3, 222, 663);
        controls.FingerDown(in, 4, 500, 300);
        controls.FingerMove(in, 4, 515, 300, 15, 0);
        float dx = 0, dy = 0;
        in.TakeMouseDelta(dx, dy);
        Check(dx == 0 && dy == 0, "tap jitter moves camera");
        controls.FingerMove(in, 4, 520, 300, 5, 0);
        in.TakeMouseDelta(dx, dy);
        Check(dx == 11 && dy == 0, "camera drag dropped the motion before the tap threshold");
        controls.FingerUp(in, 4, 520, 300);
        controls.FingerDown(in, 5, 500, 300);
        controls.FingerUp(in, 5, 500, 300);
        controls.Cancel(in);
        Check(in.TakeTouchTaps() == 0, "cancel left an attack queued");
        in.SetCaptured(false);
        controls.FingerDown(in, 6, 300, 300);
        controls.FingerMove(in, 6, 300, 284, 0, -16);
        controls.Update(in);
        controls.FingerMove(in, 6, 300, 264, 0, -20);
        Check(in.TakeWheel() == -1, "scroll lost motion before the tap threshold");
        controls.FingerUp(in, 6, 300, 264);
    }
    {
        TouchControls pad;
        Input padInput;
        pad.SetViewport(1000, 1000);
        pad.SetState(state);
        padInput.SetCaptured(true);
        pad.Update(padInput);
        pad.FingerDown(padInput, 1, 222, 663);
        pad.Update(padInput);
        Check(padInput.IsKeyDown('W'), "dpad up did not move forward");
        pad.FingerUp(padInput, 1, 222, 663);
        pad.Update(padInput);
        Check(!padInput.IsKeyDown('W'), "dpad release leaves forward held");
    }
    {
        TouchControls t;
        Input in;
        TouchState ts;
        ts.interaction = 0;
        ts.holdDelay = 0.1f;
        t.SetViewport(1000, 1000);
        t.SetState(ts);
        in.SetCaptured(true);
        t.Update(in);
        t.FingerDown(in, 1, 500, 300);
        float ax = 0, ay = 0;
        const auto now = [] {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        };
        Check(in.TouchAim(now(), ax, ay) && ax == 0.5f && ay == 0.3f, "touch aim not at finger");
        t.FingerUp(in, 1, 500, 300);
        Check(in.TakeTouchTaps() == 1, "touch tap not reported");
        t.FingerDown(in, 2, 500, 300);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        t.Update(in);
        Check(in.TouchHold(), "touch hold not reported");
        t.FingerUp(in, 2, 500, 300);
        Check(!in.TouchHold() && in.TakeTouchTaps() == 0, "touch hold leaks");
        t.FingerDown(in, 3, 500, 300);
        t.FingerMove(in, 3, 600, 300, 100, 0);
        Check(in.TouchAim(now(), ax, ay) && ax == 0.6f, "drag does not move touch aim");
        t.FingerUp(in, 3, 600, 300);
        Check(in.TakeTouchTaps() == 0, "drag counted as tap");
        Check(!in.TouchAim(now(), ax, ay), "touch aim outlives drag");
        ts.interaction = 1;
        t.SetState(ts);
        t.FingerDown(in, 4, 500, 300);
        t.FingerUp(in, 4, 500, 300);
        Check(in.TakeTouchTaps() == 0, "crosshair mode taps world");
    }
    {
        TouchControls controls;
        Input in;
        TouchState settings;
        settings.interaction = 1;
        settings.dpad = false;
        controls.SetViewport(2000, 1000);
        controls.SetState(settings);
        in.SetCaptured(true);
        controls.Update(in);
        controls.SetSafeInsets(0, 0, 150, 100);
        controls.FingerDown(in, 1, 1710, 730);
        Check(in.IsKeyDown(Key::Space), "jump missed the inset hit box");
        controls.FingerUp(in, 1, 1710, 730);
        settings.leftHanded = true;
        controls.SetState(settings);
        controls.SetSafeInsets(150, 0, 0, 100);
        controls.FingerDown(in, 2, 290, 730);
        Check(in.IsKeyDown(Key::Space), "mirrored jump missed after landscape rotation");
        controls.FingerUp(in, 2, 290, 730);
        settings.layout["jump"] = {0.4f, 0.4f};
        controls.SetState(settings);
        controls.FingerDown(in, 3, 800, 400);
        Check(in.IsKeyDown(Key::Space), "insets moved a saved button");
    }
    state.interaction = 1;
    state.dpad = false;
    touch.SetViewport(1000, 1000);
    touch.SetState(state);
    input.SetCaptured(true);
    touch.Update(input);
    touch.FingerDown(input, 1, 860, 830);
    Check(input.IsKeyDown(Key::Space), "jump touch did not press");
    state.editing = true;
    touch.SetState(state);
    touch.Update(input);
    Check(!input.IsKeyDown(Key::Space), "editor leaves jump held");
    touch.FingerUp(input, 1, 860, 830);
    state.editing = false;
    touch.SetState(state);
    touch.Update(input);
    touch.FingerDown(input, 2, 200, 800);
    touch.FingerMove(input, 2, 200, 660, 0, -140);
    Check(input.IsKeyDown('W'), "stick did not move forward");
    state.editing = true;
    touch.SetState(state);
    touch.FingerDown(input, 3, 500, 400);
    Check(!input.IsKeyDown('W'), "editor event leaves stick held");
    touch.Update(input);
    state.editing = false;
    touch.SetState(state);
    touch.Update(input);
    input.SetCaptured(false);
    touch.Update(input);
    touch.FingerDown(input, 6, 300, 300);
    Check(!input.IsMouseDown(Mouse::Left), "menu scroll presses before it knows");
    touch.FingerMove(input, 6, 300, 200, 0, -100);
    Check(!input.IsMouseDown(Mouse::Left), "menu scroll grabbed a slider");
    Check(input.TakeWheel() != 0.0f, "menu drag did not scroll");
    touch.FingerUp(input, 6, 300, 200);
    Check(!input.IsMouseDown(Mouse::Left), "menu scroll left the mouse down");
    touch.FingerDown(input, 7, 300, 300);
    touch.FingerUp(input, 7, 300, 300);
    touch.Update(input);
    Check(input.IsMouseDown(Mouse::Left), "quick menu tap released before a frame saw it");
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    touch.Update(input);
    Check(!input.IsMouseDown(Mouse::Left), "quick menu tap never released");
    touch.FingerDown(input, 4, 300, 300);
    std::this_thread::sleep_for(std::chrono::milliseconds(180));
    touch.Update(input);
    Check(input.IsMouseDown(Mouse::Left), "menu pointer did not press");
    state.editing = true;
    touch.SetState(state);
    touch.Update(input);
    Check(!input.IsMouseDown(Mouse::Left), "editor loses pointer release");
    state.editing = false;
    touch.SetState(state);
    touch.Update(input);
    input.SetCaptured(true);
    touch.Update(input);
    touch.FingerDown(input, 5, 860, 830);
    Check(input.IsKeyDown(Key::Space), "jump broken after editor exit");
    touch.Cancel(input);
    Check(!input.IsKeyDown(Key::Space), "cancel leaves jump held");
    touch.FingerDown(input, 10, 200, 660);
    Check(input.IsKeyDown(Key::Control), "full stick did not sprint");
    touch.Cancel(input);
    touch.FingerDown(input, 11, 200, 730);
    Check(input.IsKeyDown('W') && !input.IsKeyDown(Key::Control), "cancel leaked sprint into a walk");
    touch.Cancel(input);
    state.editing = true;
    touch.SetState(state);
    touch.Update(input);
    touch.FingerDown(input, 8, 860, 830);
    touch.FingerMove(input, 8, 800, 700, -60, -130);
    touch.FingerUp(input, 8, 800, 700);
    touch.FingerDown(input, 9, 840, 500);
    touch.SetState(state);
    std::map<std::string, TouchPlace> edited;
    Check(touch.TakeEditResult(edited), "Done result lost when state refreshes");
    Check(!touch.Editing(), "Done reopens the editor");
    Check(edited.contains("jump") && edited["jump"].x == .8f && edited["jump"].y == .7f,
          "Done lost the dragged button position");
    state.editing = false;
    touch.SetState(state);
    touch.Update(input);
    std::cout << "touch editor input lifetimes passed\n";
}
