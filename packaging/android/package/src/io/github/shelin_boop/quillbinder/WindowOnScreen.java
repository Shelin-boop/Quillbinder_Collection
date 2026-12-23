// Quillbinder for Android 0.109.2: is a window that the program has opened on the screen? Each window of the program is a view of
// Qt's inside the one window that Android knows. In the full system test of 2026-12-23 the Fonts window of a style was open for the
// program (it held the keys and all taps) and its view was not on the screen: nothing could be tapped until it was closed. Here the
// view is asked a moment after its window was opened, and put right when it is hidden, behind the others or without a size.
// src/android/MobileShown.cpp calls it.
package io.github.shelin_boop.quillbinder;

import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewParent;

public class WindowOnScreen {
    /**
     * Asked on Qt's thread while the window is open; done on Android's, after everything Qt has sent there before (Qt uses the same
     * queue). inFront: no other window of the program lies before the middle of this one, as Qt has their order.
     */
    public static void look(final View view, final String name, final boolean inFront) {
        new Handler(Looper.getMainLooper()).post(() -> {
            try {
                String wrong = wrongWith(view, inFront);
                if (wrong.isEmpty())
                    return;
                Log.w("qb.tablet", "windows: " + name + " is open and not on the screen: " + wrong + "; " + neighbors(view));
                putRight(view, inFront);
            } catch (RuntimeException e) {
                Log.w("qb.tablet", "windows: " + name + " could not be looked at: " + e);
            }
        });
    }

    // DIAGNOSIS ONLY
    public static void anew(final View view) {
        new Handler(Looper.getMainLooper()).post(() -> {
            ViewGroup v = (ViewGroup) view;
            View c = v.getChildAt(0);
            ViewGroup.LayoutParams p = c.getLayoutParams();
            v.removeView(c);
            v.addView(c, 0, p);
        });
    }
    public static void parts(final View view, final String when) {
        new Handler(Looper.getMainLooper()).post(() -> {
            ViewGroup v = (ViewGroup) view;
            StringBuilder s = new StringBuilder("tablet: DIAG " + when + " " + v.getWidth() + "x" + v.getHeight() + ":");
            for (int i = 0; i < v.getChildCount(); ++i) {
                View c = v.getChildAt(i);
                s.append(" [" + c.getClass().getSimpleName() + " vis " + c.getVisibility() + " " + c.getLeft() + "," + c.getTop() + " " + c.getWidth() + "x" + c.getHeight()
                    + (c instanceof android.view.TextureView ? " available " + ((android.view.TextureView) c).isAvailable() : "") + "]");
            }
            Log.i("qb.tablet", s.toString());
        });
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
        if (view.getVisibility() != View.VISIBLE)
            view.setVisibility(View.VISIBLE);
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
