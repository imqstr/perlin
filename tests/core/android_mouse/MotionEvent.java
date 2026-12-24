package android.view;

// Only the MotionEvent fields consumed by CapturedMouse, oldest sample first.
public final class MotionEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_CANCEL = 3;
    public static final int ACTION_BUTTON_PRESS = 11, ACTION_BUTTON_RELEASE = 12;
    public static final int BUTTON_PRIMARY = 1, BUTTON_SECONDARY = 2, BUTTON_TERTIARY = 4,
            BUTTON_BACK = 8, BUTTON_FORWARD = 16;
    public int buttons = 1;
    public static final int ACTION_MOVE = 2, ACTION_HOVER_MOVE = 7, ACTION_SCROLL = 8;
    public static final int TOOL_TYPE_MOUSE = 3, AXIS_RELATIVE_X = 27, AXIS_RELATIVE_Y = 28;
    public int action = ACTION_MOVE, source = InputDevice.SOURCE_MOUSE_RELATIVE, tool = TOOL_TYPE_MOUSE;
    public float[] xs = {2, -1, 4}, ys = {-5, 1, 2};
    public float axisX, axisY;

    public int getActionMasked() { return action; }
    public boolean isFromSource(int mask) { return (source & mask) == mask; }
    public int getToolType(int index) { return tool; }
    public int getButtonState() { return buttons; }
    public int getHistorySize() { return xs.length - 1; }
    public float getHistoricalX(int index) { return xs[index]; }
    public float getHistoricalY(int index) { return ys[index]; }
    public float getX() { return xs[getHistorySize()]; }
    public float getY() { return ys[getHistorySize()]; }
    public float getAxisValue(int axis) { return axis == AXIS_RELATIVE_X ? axisX : axisY; }
    public float getHistoricalAxisValue(int axis, int index) { return 0; }
}
