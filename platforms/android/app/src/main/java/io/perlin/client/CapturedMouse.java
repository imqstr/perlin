package io.perlin.client;

import android.view.InputDevice;
import android.view.MotionEvent;
import org.libsdl.app.SDLActivity;

final class CapturedMouse {
    private CapturedMouse() {}

    // SDL 3.4.18 routes captured events to its generic listener, which handles
    // hover and wheel events but drops ACTION_MOVE from captured OTG mice.
    static boolean forward(MotionEvent event) {
        int action = event.getActionMasked();
        if (action != MotionEvent.ACTION_MOVE && action != MotionEvent.ACTION_HOVER_MOVE)
            return false;
        boolean relative = event.isFromSource(InputDevice.SOURCE_MOUSE_RELATIVE);
        if (!relative && event.getToolType(0) != MotionEvent.TOOL_TYPE_MOUSE)
            return false;

        // Android batches movement. Each historical sample is a delta, not a position.
        float dx = 0, dy = 0;
        for (int i = 0; i < event.getHistorySize(); ++i) {
            dx += relative ? event.getHistoricalX(i)
                           : event.getHistoricalAxisValue(MotionEvent.AXIS_RELATIVE_X, i);
            dy += relative ? event.getHistoricalY(i)
                           : event.getHistoricalAxisValue(MotionEvent.AXIS_RELATIVE_Y, i);
        }
        dx += relative ? event.getX() : event.getAxisValue(MotionEvent.AXIS_RELATIVE_X);
        dy += relative ? event.getY() : event.getAxisValue(MotionEvent.AXIS_RELATIVE_Y);
        if (dx != 0 || dy != 0)
            SDLActivity.onNativeMouse(event.getButtonState(), action, dx, dy, true);
        return true;
    }
}
