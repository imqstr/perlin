package io.perlin.client;

import android.view.InputDevice;
import android.view.MotionEvent;
import org.libsdl.app.SDLActivity;

final class CapturedMouse {
    private static final int BUTTONS = MotionEvent.BUTTON_PRIMARY | MotionEvent.BUTTON_SECONDARY
            | MotionEvent.BUTTON_TERTIARY | MotionEvent.BUTTON_BACK | MotionEvent.BUTTON_FORWARD;
    private int buttons;

    // SDL compares the full mask with its previous state and handles one change per call.
    // Android can report both DOWN/UP and BUTTON_PRESS/RELEASE for the same click.
    private void updateButtons(int state) {
        int changed = buttons ^ (state & BUTTONS);
        while (changed != 0) {
            int bit = Integer.lowestOneBit(changed);
            buttons ^= bit;
            changed ^= bit;
            int action = (buttons & bit) != 0 ? MotionEvent.ACTION_DOWN : MotionEvent.ACTION_UP;
            SDLActivity.onNativeMouse(buttons, action, 0, 0, true);
        }
    }

    void release() {
        updateButtons(0);
    }

    boolean forward(MotionEvent event) {
        int action = event.getActionMasked();
        boolean relative = event.isFromSource(InputDevice.SOURCE_MOUSE_RELATIVE);
        if (!relative && event.getToolType(0) != MotionEvent.TOOL_TYPE_MOUSE)
            return false;

        switch (action) {
            case MotionEvent.ACTION_CANCEL:
                release();
                return true;
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_BUTTON_PRESS:
            case MotionEvent.ACTION_BUTTON_RELEASE:
                updateButtons(event.getButtonState());
                return true;
            case MotionEvent.ACTION_MOVE:
            case MotionEvent.ACTION_HOVER_MOVE:
                break;
            default:
                return false;
        }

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
