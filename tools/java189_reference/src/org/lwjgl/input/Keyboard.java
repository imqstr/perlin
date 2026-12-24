package org.lwjgl.input;

import java.util.ArrayDeque;
import java.util.HashSet;
import java.util.Set;

/** Scripted replacement for the LWJGL keyboard: the harness queues key events. */
public final class Keyboard {
    public static final ArrayDeque<int[]> QUEUE = new ArrayDeque<int[]>();
    private static final Set<Integer> DOWN = new HashSet<Integer>();
    private static int[] current = {0, 0};

    public static void push(int key, boolean down) {
        QUEUE.add(new int[] {key, down ? 1 : 0});
    }

    public static boolean next() {
        int[] event = QUEUE.poll();
        if (event == null)
            return false;
        current = event;
        if (event[1] != 0)
            DOWN.add(event[0]);
        else
            DOWN.remove(event[0]);
        return true;
    }

    public static int getEventKey() {
        return current[0];
    }

    public static boolean getEventKeyState() {
        return current[1] != 0;
    }

    public static char getEventCharacter() {
        return 0;
    }

    public static boolean isKeyDown(int key) {
        return DOWN.contains(key);
    }

    public static boolean isRepeatEvent() {
        return false;
    }

    public static boolean isCreated() {
        return true;
    }

    public static void enableRepeatEvents(boolean enable) {}

    public static String getKeyName(int key) {
        return "KEY" + key;
    }
}
