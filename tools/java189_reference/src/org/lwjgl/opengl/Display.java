package org.lwjgl.opengl;

/** The harness has no window; the client only asks whether it has focus. */
public final class Display {
    public static boolean isActive() {
        return true;
    }

    public static boolean isCreated() {
        return true;
    }

    public static boolean isCloseRequested() {
        return false;
    }

    public static void setVSyncEnabled(boolean enabled) {}

    public static int getWidth() {
        return 854;
    }

    public static int getHeight() {
        return 480;
    }
}
