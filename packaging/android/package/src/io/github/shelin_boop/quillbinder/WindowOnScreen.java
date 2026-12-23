// Quillbinder for Android 0.109.2: is a window that the program has opened on the screen? Each window of the program is a view of
// Qt's inside the one window that Android knows. Now and then such a view stayed hidden (the Fonts window of a style, a submenu): the
// window was open for the program, held the keys and all taps, and nothing could be tapped until it was closed. The cause: Qt 6.12.1
// (QtWindow.updateWindow) gives a view its place and tells it to show itself with View.post() from its own thread, and Android loses
// what is posted at the very moment it takes the new view in (docs/dev-notes/android.md). Here the view is asked a moment after its
// window was opened; when it is hidden, Qt says it again. src/android/MobileShown.cpp calls it.
package io.github.shelin_boop.quillbinder;

import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewParent;

public class WindowOnScreen {
    private static final int PATIENT = 8, LAST = 12; // (looks, 150 ms apart)
    private static volatile int found = 0;

    /** So many windows were not on the screen since the program started. */
    public static int found() {
        return found;
    }

    /** To Qt: the window of this view was not on the screen at this look; stepped in: Qt is to say its place again and to draw it. */
    private static native void missing(int viewId, int time, boolean steppedIn);

    /**
     * Asked on Qt's thread while the window is open; done on Android's, after everything Qt has sent there before (Qt uses the same
     * queue). inFront: no other window of the program lies before the middle of this one, as Qt has their order. time: 0 for a first look.
     */
    public static void look(final View view, final String name, final boolean inFront, final int time) {
        new Handler(Looper.getMainLooper()).post(() -> {
            try {
                String wrong = wrongWith(view, inFront);
                if (wrong.isEmpty())
                    return;
                // A hidden one: what Qt told it is lost, nobody is going to say it again. Everything else may be right in a moment: Android has not placed
                // the view yet, or a submenu that has just opened, which fills the whole screen until it has its place. Bringing the menu forward then
                // put it before its own submenu (A-T07 of run 51364724093). So it has to be wrong twice, with nothing on its way.
                // (A view in no window yet, or in one that Android has taken away meanwhile, gets everything once it is taken in.)
                boolean hidden = view.getVisibility() != View.VISIBLE && view.getParent() instanceof ViewGroup;
                if (!hidden && time < LAST && (time == 0 || !(view.getParent() instanceof ViewGroup) || (time < PATIENT && placing(view)))) {
                    missing(view.getId(), time, false);
                    return;
                }
                ++found;
                Log.w("qb.tablet", "windows: " + name + " is open and not on the screen: " + wrong + "; " + neighbors(view));
                if (!hidden)
                    putRight(view, inFront);
                if (time < LAST)
                    missing(view.getId(), time, true);
            } catch (RuntimeException | UnsatisfiedLinkError e) {
                Log.w("qb.tablet", "windows: " + name + " could not be looked at: " + e);
            }
        });
    }

    /** Android has still to place one of the program's windows. */
    private static boolean placing(View view) {
        ViewGroup all = (ViewGroup) view.getParent();
        for (int i = 0; i < all.getChildCount(); ++i)
            if (all.getChildAt(i).getVisibility() == View.VISIBLE && all.getChildAt(i).isLayoutRequested())
                return true;
        return false;
    }

    /** What keeps the view from being seen and tapped; empty: nothing. */
    static String wrongWith(View view, boolean inFront) {
        ViewParent p = view.getParent();
        if (!(p instanceof ViewGroup))
            return "it is in no window";
        ViewGroup all = (ViewGroup) p;
        String wrong = "";
        if (view.getVisibility() != View.VISIBLE)
            wrong += "hidden ";
        ViewGroup.LayoutParams size = view.getLayoutParams();
        if (view.getWidth() <= 0 || view.getHeight() <= 0 || (size.width > 0 && size.width != view.getWidth())
                || (size.height > 0 && size.height != view.getHeight()))
            wrong += "size " + view.getWidth() + "x" + view.getHeight() + ", not " + size.width + "x" + size.height + " ";
        if (inFront && before(view, all) != null)
            wrong += "behind another ";
        return wrong.trim();
    }

    private static View before(View view, ViewGroup all) {
        int x = (view.getLeft() + view.getRight()) / 2, y = (view.getTop() + view.getBottom()) / 2;
        for (int i = all.getChildCount() - 1; i > all.indexOfChild(view); --i) {
            View other = all.getChildAt(i);
            if (other.getVisibility() == View.VISIBLE && x >= other.getLeft() && x < other.getRight() && y >= other.getTop()
                    && y < other.getBottom())
                return other;
        }
        return null;
    }

    private static void putRight(View view, boolean inFront) {
        if (!(view.getParent() instanceof ViewGroup))
            return;
        ViewGroup all = (ViewGroup) view.getParent();
        if (inFront && before(view, all) != null)
            all.bringChildToFront(view);
        // (a view that waits for a size that nobody is going to give it: everything above it is told anew)
        View top = view;
        for (ViewParent up = view.getParent(); up instanceof View; up = up.getParent()) {
            top.forceLayout();
            top = (View) up;
        }
        top.requestLayout();
        all.invalidate();
    }

    /** The program's windows as Android has them, from the back to the front. */
    static String neighbors(View view) {
        if (!(view.getParent() instanceof ViewGroup))
            return "alone";
        ViewGroup all = (ViewGroup) view.getParent();
        StringBuilder s = new StringBuilder("from the back:");
        for (int i = 0; i < all.getChildCount(); ++i) {
            View v = all.getChildAt(i);
            s.append(v == view ? " [THIS " : " [").append(v.getVisibility() == View.VISIBLE ? "shown " : "hidden ").append(v.getLeft()).append(',')
                .append(v.getTop()).append(' ').append(v.getWidth()).append('x').append(v.getHeight())
                .append(v.isLayoutRequested() ? " waits for its place" : "").append(']');
        }
        return s.toString();
    }
}
