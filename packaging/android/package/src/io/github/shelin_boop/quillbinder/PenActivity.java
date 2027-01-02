// Quillbinder for Android (Android 0.100.0, to-do item 112): Qt's activity with the pen's own facts. Qt turns a stylus into
// touch events without its barrel button, its eraser end or its hovering; handwriting needs them (src/ui/PenInput.h: the
// writing area tells the pen from the finger, the barrel button switches what the pen does, the hand protection ignores
// touches around the pen). Every stylus event is reported to src/android/MobilePen.cpp before Qt gets it; touches that
// Android cancels as a resting palm (FLAG_CANCELED, Android 13 and later) are counted there for the log.
// Android 0.109.2: a press goes through the small help text that a resting pen or mouse brings up, as on a computer.
// Android 0.113.0: a tap stays a tap when the window moves under the finger (see touchDispatched()).
package io.github.shelin_boop.quillbinder;

import android.os.Build;
import android.view.MotionEvent;
import android.view.View;

public class PenActivity extends org.qtproject.qt.android.bindings.QtActivity {
    private static native void penSample(boolean inRange, boolean tipDown, boolean sideButton, boolean eraser, float pressure,
            long cameDown);
    private static native void palmCanceled();
    private static boolean ready = true;

    static {
        org.qtproject.qt.android.DragRepair.install(); // (Android 0.116.0: before Qt's part is loaded)
    }

    private static void report(MotionEvent e) {
        if (!ready)
            return;
        for (int i = 0; i < e.getPointerCount(); i++) {
            int tool = e.getToolType(i);
            if (tool != MotionEvent.TOOL_TYPE_STYLUS && tool != MotionEvent.TOOL_TYPE_ERASER)
                continue;
            int action = e.getActionMasked();
            // (a pen that goes up is gone until it hovers: Android says that with the next event, and a pen that cannot hover, or was taken
            // away at once, sends none. It counted as near for good, and where a pen is near a finger is the hand that holds it)
            boolean out = action == MotionEvent.ACTION_HOVER_EXIT || action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_UP
                    || (action == MotionEvent.ACTION_POINTER_UP && e.getActionIndex() == i);
            boolean up = out || action == MotionEvent.ACTION_HOVER_MOVE || action == MotionEvent.ACTION_HOVER_ENTER;
            boolean down = action == MotionEvent.ACTION_DOWN
                    || (action == MotionEvent.ACTION_POINTER_DOWN && e.getActionIndex() == i);
            int buttons = e.getButtonState();
            boolean side = (buttons & (MotionEvent.BUTTON_STYLUS_PRIMARY | MotionEvent.BUTTON_STYLUS_SECONDARY
                    | MotionEvent.BUTTON_SECONDARY | MotionEvent.BUTTON_TERTIARY)) != 0;
            try {
                penSample(!out, !up, side, tool == MotionEvent.TOOL_TYPE_ERASER, up ? 0f : e.getPressure(i),
                        down ? e.getEventTime() : 0);
            } catch (UnsatisfiedLinkError err) {
                ready = false;   // (the program's library has not registered its part yet: the start, before Qt runs)
            }
            return;
        }
        if (Build.VERSION.SDK_INT >= 33 && (e.getFlags() & MotionEvent.FLAG_CANCELED) != 0) {
            try {
                palmCanceled();
            } catch (UnsatisfiedLinkError err) {
                ready = false;
            }
        }
    }

    /** src/android/MobilePen.cpp calls this when its two functions are registered. */
    public static void nativeReady() {
        ready = true;
    }

    // Qt shows the help text in a view of its own, close beside the pointer, and a view that is there takes the press for itself.
    // src/android/MobilePen.cpp marks it when it comes; Qt itself closes it at the press.
    private void helpTextAside() {
        View text;
        while ((text = getWindow().getDecorView().findViewWithTag("qb_help_text")) != null) {
            text.setTag(null);
            text.setVisibility(View.INVISIBLE);
        }
    }

    // Where the window's upper left corner was on the screen when the finger came down, and where it is now.
    private final int[] cornerThen = new int[2], corner = new int[2];

    // While one writes in a field low on the screen, Android has the whole window moved up above the on-screen keyboard. A finger that comes down
    // elsewhere takes the focus from the field, Qt closes the keyboard, and the window goes back to its place while the finger is still on the
    // glass: the finger, which had not moved, was somewhere else in the window when it went up, and the tap was taken for a swipe or went to
    // the wrong thing. A touch keeps the places of the moment when it began (Android 0.113.0).
    private boolean touchDispatched(MotionEvent e) {
        getWindow().getDecorView().getLocationOnScreen(corner);
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) {
            cornerThen[0] = corner[0];
            cornerThen[1] = corner[1];
        }
        int x = corner[0] - cornerThen[0], y = corner[1] - cornerThen[1];
        if (x == 0 && y == 0)
            return super.dispatchTouchEvent(e);
        e.offsetLocation(x, y);
        boolean taken = super.dispatchTouchEvent(e);
        e.offsetLocation(-x, -y);
        return taken;
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent e) {
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN || e.getActionMasked() == MotionEvent.ACTION_POINTER_DOWN)
            helpTextAside();
        report(e);
        return touchDispatched(e);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        report(e);
        return super.dispatchGenericMotionEvent(e);
    }
}
