package org.lwjgl.input;

import java.util.ArrayDeque;

/** Scripted replacement for the LWJGL mouse: the harness queues button events. */
public final class Mouse {
    public static final ArrayDeque<int[]> QUEUE = new ArrayDeque<int[]>();
    private static int[] current = {-1, 0, 0};

    public static void push(int button, boolean down) {
        QUEUE.add(new int[] {button, down ? 1 : 0, 0});
    }

    public static boolean next() {
        int[] event = QUEUE.poll();
        if (event == null)
            return false;
        current = event;
        return true;
    }

    public static int getEventButton() {
        return current[0];
    }

    public static boolean getEventButtonState() {
        return current[1] != 0;
    }

    public static int getEventDWheel() {
        return current[2];
    }

    public static int getEventX() {
        return 0;
    }

    public static int getEventY() {
        return 0;
    }

    public static int getX() {
        return 0;
    }

    public static int getY() {
        return 0;
    }

    public static int getDX() {
        return 0;
    }

    public static int getDY() {
        return 0;
    }

    public static int getDWheel() {
        return 0;
    }

    public static boolean isButtonDown(int button) {
        return false;
    }

    public static boolean isCreated() {
        return true;
    }

    public static boolean isInsideWindow() {
        return true;
    }

    public static void setGrabbed(boolean grabbed) {}

    public static void setCursorPosition(int x, int y) {}

    public static String getButtonName(int button) {
        return "BUTTON" + button;
    }

    public static int getButtonIndex(String name) {
        return -1;
    }
}
