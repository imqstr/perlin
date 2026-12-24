package org.libsdl.app;

public class SDLActivity {
    public static int calls, action, buttons;
    public static float dx, dy;
    public static void onNativeMouse(int state, int event, float x, float y, boolean relative) {
        if (!relative)
            throw new AssertionError("lost capture or button state");
        buttons = state;
        calls++;
        action = event;
        dx = x;
        dy = y;
    }
}
