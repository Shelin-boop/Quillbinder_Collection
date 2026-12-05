// Quillbinder for Android (Android 0.100.0, to-do item 112): Qt's activity with the pen's own facts. Qt turns a stylus into
// touch events without its barrel button, its eraser end or its hovering; handwriting needs them (src/ui/PenInput.h: the
// writing area tells the pen from the finger, the barrel button switches what the pen does, the hand protection ignores
// touches around the pen). Every stylus event is reported to src/android/MobilePen.cpp before Qt gets it; touches that
// Android cancels as a resting palm (FLAG_CANCELED, Android 13 and later) are counted there for the log.
package io.github.shelin_boop.quillbinder;

import android.os.Build;
import android.view.MotionEvent;

public class PenActivity extends org.qtproject.qt.android.bindings.QtActivity {
    private static native void penSample(boolean inRange, boolean tipDown, boolean sideButton, boolean eraser, float pressure);
    private static native void palmCanceled();
    private static boolean ready = true;

    private static void report(MotionEvent e) {
        if (!ready)
            return;
        for (int i = 0; i < e.getPointerCount(); i++) {
            int tool = e.getToolType(i);
            if (tool != MotionEvent.TOOL_TYPE_STYLUS && tool != MotionEvent.TOOL_TYPE_ERASER)
                continue;
            int action = e.getActionMasked();
            boolean out = action == MotionEvent.ACTION_HOVER_EXIT || action == MotionEvent.ACTION_CANCEL;
            boolean up = out || action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_HOVER_MOVE
                    || action == MotionEvent.ACTION_HOVER_ENTER
                    || (action == MotionEvent.ACTION_POINTER_UP && e.getActionIndex() == i);
            int buttons = e.getButtonState();
            boolean side = (buttons & (MotionEvent.BUTTON_STYLUS_PRIMARY | MotionEvent.BUTTON_STYLUS_SECONDARY
                    | MotionEvent.BUTTON_SECONDARY | MotionEvent.BUTTON_TERTIARY)) != 0;
            try {
                penSample(!out, !up, side, tool == MotionEvent.TOOL_TYPE_ERASER, up ? 0f : e.getPressure(i));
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

    @Override
    public boolean dispatchTouchEvent(MotionEvent e) {
        report(e);
        return super.dispatchTouchEvent(e);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        report(e);
        return super.dispatchGenericMotionEvent(e);
    }
}
