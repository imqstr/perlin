package org.lwjgl;

/** Deterministic clock: 50 ms per simulated tick. */
public final class Sys {
    public static long millis = 1000;

    public static long getTimerResolution() {
        return 1000;
    }

    public static long getTime() {
        return millis;
    }

    public static String getVersion() {
        return "harness";
    }
}
