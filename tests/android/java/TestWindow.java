// The window's facts for the system test on Android (Android 0.106.0, item 346; test builds only): where Android's status and
// navigation bars are (the window's insets, shown and hidden ones), how large the activity's window is, and where Qt's own view
// of the program's main window lies on the screen. Android 15 and later draw an app that targets API 35 or later under its bars
// (edge to edge), so the case A-W01 compares the program's menus, toolbars and bottom line with these numbers. Everything is read
// on Android's UI thread. Written for this test only.
package io.github.shelin_boop.quillbinder;

import android.app.Activity;
import android.content.ClipData;
import android.graphics.Color;
import android.graphics.Insets;
import android.os.Build;
import android.view.DragEvent;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.FrameLayout;

import java.util.ArrayDeque;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public class TestWindow {
    // One line: "<shown: left top right bottom> <all: left top right bottom> <window: width height x y> <Qt's view: x y width
    // height> <API level> <Qt's view's class>", in the screen's pixels; "error ..." when Android did not answer.
    // Asked for with factsStart() and fetched with factsNow(), "" until the answer is there: Android's thread may itself be waiting for the
    // program's thread just then (the on-screen keyboard asks for the text at the cursor), and that one must not stand still meanwhile
    // (cs_plat_android.cpp, windowFacts).
    private static volatile String facts = "";
    private static volatile int asked = 0;

    public static void factsStart(final Activity activity) {
        final int number = ++asked;
        facts = "";
        activity.runOnUiThread(() -> {
            String now;
            try {
                now = read(activity);
            } catch (Throwable t) {
                now = "error: " + t;
            }
            if (number == asked)
                facts = now;
        });
    }

    public static String factsNow() {
        return facts;
    }

    /** A view of Qt's: "" when it can be seen and tapped, else what is wrong with it (WindowOnScreen.java, on Android's UI thread). */
    public static String stateOf(final Activity activity, final View view, final boolean inFront) {
        final String[] out = {"error: no answer from Android's UI thread"};
        final CountDownLatch done = new CountDownLatch(1);
        activity.runOnUiThread(() -> {
            try {
                final String wrong = WindowOnScreen.wrongWith(view, inFront);
                out[0] = wrong.isEmpty() ? "" : wrong + "; " + WindowOnScreen.neighbors(view);
            } catch (Throwable t) {
                out[0] = "error: " + t;
            }
            done.countDown();
        });
        try {
            done.await(4, TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            return "error: interrupted";
        }
        return out[0];
    }

    /** Takes a view of Qt's off the screen, as Android once had one: "hidden", "behind" the others, or without its "size". */
    public static void spoil(final Activity activity, final View view, final String how) {
        activity.runOnUiThread(() -> {
            if (how.equals("hidden")) {
                view.setVisibility(View.INVISIBLE);
            } else if (how.equals("size")) {
                view.layout(view.getLeft(), view.getTop(), view.getLeft() + 40, view.getTop() + 40);
            } else if (view.getParent() instanceof ViewGroup) {
                final ViewGroup all = (ViewGroup) view.getParent();
                for (int i = all.indexOfChild(view); i > 0; --i)
                    all.bringChildToFront(all.getChildAt(0)); // (the ones below it, in their order)
            }
        });
    }

    private static View other = null;
    private static volatile String otherAt = "", otherTook = "";

    /**
     * (Android 0.116.0, A-W18) a square at the window's right edge that stands for another app: what is dragged onto it is taken, and Android
     * tells the program no more than that somebody took it. Its middle on the screen: otherAppAt(), once it is there.
     */
    public static void otherApp(final Activity activity, final boolean there) {
        otherAt = "";
        otherTook = "";
        activity.runOnUiThread(() -> {
            if (other != null && other.getParent() instanceof ViewGroup)
                ((ViewGroup) other.getParent()).removeView(other);
            other = null;
            if (!there)
                return;
            final View v = new View(activity);
            v.setBackgroundColor(Color.rgb(90, 120, 90));
            v.setOnDragListener((view, event) -> {
                if (event.getAction() == DragEvent.ACTION_DROP) {
                    final ClipData data = event.getClipData();
                    final CharSequence text = data != null && data.getItemCount() > 0 ? data.getItemAt(0).getText() : null;
                    otherTook = "took: " + (text == null ? "" : text);
                }
                return true;
            });
            v.addOnLayoutChangeListener((view, l, t, r, b, l0, t0, r0, b0) -> {
                final int[] at = new int[2];
                view.getLocationOnScreen(at);
                otherAt = (at[0] + view.getWidth() / 2) + " " + (at[1] + view.getHeight() / 2);
            });
            ((ViewGroup) activity.getWindow().getDecorView()).addView(v, new FrameLayout.LayoutParams(240, 240, Gravity.END | Gravity.CENTER_VERTICAL));
            other = v;
        });
    }

    public static String otherAppAt() {
        return otherAt;
    }

    /** "took: " and the text; empty: nothing was dropped there. */
    public static String otherAppTook() {
        return otherTook;
    }

    private static CountDownLatch held = null;

    /** Android's thread stands still until letGo(), 1.5 s at most: a view that Qt makes meanwhile is not taken in yet. */
    public static void hold(final Activity activity) {
        final CountDownLatch stands = new CountDownLatch(1);
        final CountDownLatch go = new CountDownLatch(1);
        held = go;
        activity.runOnUiThread(() -> {
            stands.countDown();
            try {
                go.await(1500, TimeUnit.MILLISECONDS);
            } catch (InterruptedException e) {
                return;
            }
        });
        try {
            stands.await(4, TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            return;
        }
    }

    public static void letGo() {
        held.countDown();
    }

    /**
     * While Android's thread is held: what Qt has told a new view (its place, and to show itself) is lost, as when Android takes the view in at
     * the moment Qt tells it. "": it is lost; else why not.
     */
    public static String lose(final View view) {
        try {
            for (Class<?> c = view.getClass(); c != null; c = c.getSuperclass()) {
                for (java.lang.reflect.Field f : c.getDeclaredFields()) {
                    if (!f.getName().equals("m_applyUpdate"))
                        continue;
                    f.setAccessible(true);
                    if (view.isAttachedToWindow())
                        return "Android has the view already";
                    view.removeCallbacks((Runnable) f.get(view));
                    return "";
                }
            }
            return "Qt's view has no m_applyUpdate";
        } catch (IllegalAccessException e) {
            return "error: " + e;
        }
    }

    private static String read(Activity activity) {
        final View decor = activity.getWindow().getDecorView();
        final WindowInsets wi = decor.getRootWindowInsets();
        int l = 0, t = 0, r = 0, b = 0, al = 0, at = 0, ar = 0, ab = 0;
        if (wi != null) {
            if (Build.VERSION.SDK_INT >= 30) {
                final Insets shown = wi.getInsets(WindowInsets.Type.systemBars());
                final Insets all = wi.getInsetsIgnoringVisibility(WindowInsets.Type.systemBars());
                l = shown.left; t = shown.top; r = shown.right; b = shown.bottom;
                al = all.left; at = all.top; ar = all.right; ab = all.bottom;
            } else {
                l = wi.getSystemWindowInsetLeft(); t = wi.getSystemWindowInsetTop();
                r = wi.getSystemWindowInsetRight(); b = wi.getSystemWindowInsetBottom();
                al = wi.getStableInsetLeft(); at = wi.getStableInsetTop();
                ar = wi.getStableInsetRight(); ab = wi.getStableInsetBottom();
            }
        }
        final int[] d = new int[2];
        decor.getLocationOnScreen(d);
        // Qt's view of the main window: the largest shown view of Qt's window class (a popup is a smaller one)
        View best = null;
        long bestArea = -1;
        final ArrayDeque<View> todo = new ArrayDeque<View>();
        todo.add(decor);
        while (!todo.isEmpty()) {
            final View v = todo.poll();
            final String name = v.getClass().getName();
            if (v != decor && v.isShown() && name.startsWith("org.qtproject.qt.android.QtWindow")) {
                final long area = (long) v.getWidth() * (long) v.getHeight();
                if (area > bestArea) {
                    bestArea = area;
                    best = v;
                }
            }
            if (v instanceof ViewGroup) {
                final ViewGroup g = (ViewGroup) v;
                for (int i = 0; i < g.getChildCount(); ++i)
                    todo.add(g.getChildAt(i));
            }
        }
        int qx = -1, qy = -1, qw = 0, qh = 0;
        String qName = "none";
        if (best != null) {
            final int[] q = new int[2];
            best.getLocationOnScreen(q);
            qx = q[0]; qy = q[1]; qw = best.getWidth(); qh = best.getHeight();
            qName = best.getClass().getName();
        }
        return l + " " + t + " " + r + " " + b + " " + al + " " + at + " " + ar + " " + ab + " " + decor.getWidth() + " "
            + decor.getHeight() + " " + d[0] + " " + d[1] + " " + qx + " " + qy + " " + qw + " " + qh + " "
            + Build.VERSION.SDK_INT + " " + qName;
    }
}
