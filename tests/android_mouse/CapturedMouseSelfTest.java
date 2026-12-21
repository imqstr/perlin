package io.perlin.client;

import android.view.MotionEvent;
import org.libsdl.app.SDLActivity;

public final class CapturedMouseSelfTest {
    public static void main(String[] args) {
        CapturedMouse mouse = new CapturedMouse();
        MotionEvent e = new MotionEvent();
        if (!mouse.forward(e) || SDLActivity.calls != 1 || SDLActivity.dx != 5 ||
                SDLActivity.dy != -2 || SDLActivity.buttons != 1 || SDLActivity.action != MotionEvent.ACTION_MOVE)
            throw new AssertionError("captured drag must sum the relative samples exactly once");
        e.action = MotionEvent.ACTION_SCROLL;
        if (mouse.forward(e) || SDLActivity.calls != 1)
            throw new AssertionError("scroll belongs to SDL");
        e.action = MotionEvent.ACTION_HOVER_MOVE;
        e.source = 0x2002;
        e.xs = new float[]{1024};
        e.ys = new float[]{600};
        e.axisY = -3;
        if (!mouse.forward(e) || SDLActivity.calls != 2 || SDLActivity.dx != 0 ||
                SDLActivity.dy != -3 || SDLActivity.action != MotionEvent.ACTION_HOVER_MOVE)
            throw new AssertionError("absolute coordinates became camera movement");
        e.tool = 2;
        if (mouse.forward(e) || SDLActivity.calls != 2)
            throw new AssertionError("pen input belongs to SDL");
        e = new MotionEvent();
        e.action = MotionEvent.ACTION_DOWN;
        if (!mouse.forward(e) || SDLActivity.calls != 3 || SDLActivity.action != MotionEvent.ACTION_DOWN
                || SDLActivity.buttons != 1 || SDLActivity.dx != 0 || SDLActivity.dy != 0)
            throw new AssertionError("left click must start mining without moving the camera");
        e.action = MotionEvent.ACTION_BUTTON_PRESS;
        if (!mouse.forward(e) || SDLActivity.calls != 3)
            throw new AssertionError("duplicate press repeated the attack");
        e.buttons = 3;
        if (!mouse.forward(e) || SDLActivity.calls != 4 || SDLActivity.buttons != 3
                || SDLActivity.action != MotionEvent.ACTION_DOWN)
            throw new AssertionError("right click while mining was lost");
        e.buttons = 2;
        e.action = MotionEvent.ACTION_BUTTON_RELEASE;
        if (!mouse.forward(e) || SDLActivity.buttons != 2 || SDLActivity.action != MotionEvent.ACTION_UP)
            throw new AssertionError("releasing attack must preserve use");
        e.buttons = 0;
        e.action = MotionEvent.ACTION_UP;
        if (!mouse.forward(e) || SDLActivity.buttons != 0 || SDLActivity.calls != 6)
            throw new AssertionError("use remained held");
        e.action = MotionEvent.ACTION_BUTTON_PRESS;
        e.buttons = 2;
        mouse.forward(e);
        mouse.release();
        if (SDLActivity.calls != 8 || SDLActivity.buttons != 0 || SDLActivity.action != MotionEvent.ACTION_UP)
            throw new AssertionError("losing pointer capture must release use");
        e.buttons = 3;
        mouse.forward(e);
        e.action = MotionEvent.ACTION_CANCEL;
        if (!mouse.forward(e) || SDLActivity.calls != 12 || SDLActivity.buttons != 0)
            throw new AssertionError("cancel must release each held button");
        System.out.println("Android captured mouse checks passed");
    }
}
