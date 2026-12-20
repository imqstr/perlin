package io.perlin.client;

import android.view.MotionEvent;
import org.libsdl.app.SDLActivity;

public final class CapturedMouseSelfTest {
    public static void main(String[] args) {
        MotionEvent e = new MotionEvent();
        if (!CapturedMouse.forward(e) || SDLActivity.calls != 1 || SDLActivity.dx != 5 ||
                SDLActivity.dy != -2 || SDLActivity.action != MotionEvent.ACTION_MOVE)
            throw new AssertionError("captured drag must sum the relative samples exactly once");
        e.action = MotionEvent.ACTION_SCROLL;
        if (CapturedMouse.forward(e) || SDLActivity.calls != 1)
            throw new AssertionError("scroll belongs to SDL");
        e.action = MotionEvent.ACTION_HOVER_MOVE;
        e.source = 0x2002;
        e.xs = new float[]{1024};
        e.ys = new float[]{600};
        e.axisY = -3;
        if (!CapturedMouse.forward(e) || SDLActivity.calls != 2 || SDLActivity.dx != 0 ||
                SDLActivity.dy != -3 || SDLActivity.action != MotionEvent.ACTION_HOVER_MOVE)
            throw new AssertionError("absolute coordinates became camera movement");
        e.tool = 2;
        if (CapturedMouse.forward(e) || SDLActivity.calls != 2)
            throw new AssertionError("pen input belongs to SDL");
        System.out.println("Android captured mouse checks passed");
    }
}
