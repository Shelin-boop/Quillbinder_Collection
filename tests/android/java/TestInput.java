// Keys and a pointer for the system test on Android (Android 0.106.0, item 343; test builds only): what xdotool, sender.py and
// keys.py do through the X server on Linux and SendInput on Windows. An app may put input events into its own windows through
// Android's input dispatcher (Instrumentation, no permission needed for windows of its own user id), so the keys reach the program
// in a second process of the app (ChildActivity.java) or the app itself as a writer's keyboard and mouse do: through Android's
// input path into the window that has the focus. Every event is sent from one worker thread. Written for this test only.
// (Android 0.109.0) The pointer's events go to the window's own views in the process that shows it (pointerStart): Android 16
// refuses an app's injected pointer events.
package io.github.shelin_boop.quillbinder;

import android.app.Activity;
import android.app.Instrumentation;
import android.os.SystemClock;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.io.BufferedWriter;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;
import java.util.concurrent.Callable;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;

public class TestInput {
    private static final Instrumentation inst = new Instrumentation();
    private static final ExecutorService worker = Executors.newSingleThreadExecutor();
    private static volatile boolean senderRunning = false;
    private static volatile boolean senderStop = false;
    private static float pointerX = 0, pointerY = 0;   // where the pointer is (a script goes on from the last one's place, as xdotool's)
    private static int pointerButtons = 0;              // the buttons held down (a drag goes on over several scripts)
    private static long pointerDown = 0;
    private static int keyMeta = 0;                     // the modifier keys held down (key())

    private static int codeOf(String name) {
        switch (name.toLowerCase()) {
            case "return": case "enter": return KeyEvent.KEYCODE_ENTER;
            case "escape": case "esc": return KeyEvent.KEYCODE_ESCAPE;
            case "tab": return KeyEvent.KEYCODE_TAB;
            case "space": return KeyEvent.KEYCODE_SPACE;
            case "backspace": return KeyEvent.KEYCODE_DEL;
            case "delete": return KeyEvent.KEYCODE_FORWARD_DEL;
            case "home": return KeyEvent.KEYCODE_MOVE_HOME;
            case "end": return KeyEvent.KEYCODE_MOVE_END;
            case "up": return KeyEvent.KEYCODE_DPAD_UP;
            case "down": return KeyEvent.KEYCODE_DPAD_DOWN;
            case "left": return KeyEvent.KEYCODE_DPAD_LEFT;
            case "right": return KeyEvent.KEYCODE_DPAD_RIGHT;
            case "page_up": case "prior": return KeyEvent.KEYCODE_PAGE_UP;
            case "page_down": case "next": return KeyEvent.KEYCODE_PAGE_DOWN;
            case "insert": return KeyEvent.KEYCODE_INSERT;
            case "minus": return KeyEvent.KEYCODE_MINUS;
            case "plus": return KeyEvent.KEYCODE_PLUS;
            case "equal": return KeyEvent.KEYCODE_EQUALS;
            case "comma": return KeyEvent.KEYCODE_COMMA;
            case "period": return KeyEvent.KEYCODE_PERIOD;
            case "back": return KeyEvent.KEYCODE_BACK;   // (Android's Back, the on-screen keyboard's and the bar's way to close)
            default: break;
        }
        if (name.length() >= 2 && (name.charAt(0) == 'F' || name.charAt(0) == 'f')) {
            try {
                int n = Integer.parseInt(name.substring(1));
                if (n >= 1 && n <= 12)
                    return KeyEvent.KEYCODE_F1 + n - 1;
            } catch (NumberFormatException e) {
                // not a function key
            }
        }
        if (name.length() == 1) {
            char c = Character.toLowerCase(name.charAt(0));
            if (c >= 'a' && c <= 'z')
                return KeyEvent.KEYCODE_A + (c - 'a');
            if (c >= '0' && c <= '9')
                return KeyEvent.KEYCODE_0 + (c - '0');
        }
        return KeyEvent.KEYCODE_UNKNOWN;
    }

    // (Android 0.109.0) this process's activity, which the C++ side gives before each input (cs_plat_android.cpp, driver.cpp)
    private static volatile Activity own;

    public static void setActivity(Activity a) {
        own = a;
    }

    // (Android 0.109.0) a key goes through Android's own input path first; one Android refuses (Instrumentation: "requires ... the
    // INJECT_EVENTS permission": X-07's Return into a second process's window, S-W17's sender in the app's own window, the full runs
    // of 2026-12-19, also after 2 s of trying again) goes to the views of this process's window, as Android's input path gives a key
    // once its dispatcher has chosen the window. The C++ side sends keys from the process whose window is in front.
    private static void send(KeyEvent e) {
        if (SECOND && onUiThread(own, decor -> decor.dispatchKeyEvent(fromKeyboard(e))))
            return;
        try {
            inst.sendKeySync(e);
        } catch (SecurityException refused) {
            if (!onUiThread(own, decor -> decor.dispatchKeyEvent(fromKeyboard(e))))
                throw refused;
        }
    }

    // (Android 0.109.0) in a second process of the system test (a program the case started: ":child1" to ":child4") a key goes
    // straight to the views of that program's own window, on its activity's thread, as Android's input path hands it on once its
    // dispatcher has chosen the window. Android's injection there waited for each key to be finished, up to about two seconds a key:
    // 15 s of fast typing took 560 to 655 s (X-10 to X-12), X-01's second minute 780 s, the full run of 2026-12-20. The app's own
    // process keeps Android's input path, which the typing gate's numbers were measured through.
    private static final boolean SECOND = secondProcess();

    private static boolean secondProcess() {
        try {
            final String name = android.app.Application.getProcessName();
            return name != null && name.contains(":");
        } catch (Throwable t) {
            return false;
        }
    }

    // a key as a keyboard's (Instrumentation gives the same source to an event without one)
    private static KeyEvent fromKeyboard(KeyEvent e) {
        final KeyEvent k = new KeyEvent(e);
        if (k.getSource() == InputDevice.SOURCE_UNKNOWN)
            k.setSource(InputDevice.SOURCE_KEYBOARD);
        return k;
    }

    // the sender's key: in a second process handed to the window's thread without waiting for it, as a keyboard does not wait (in
    // order: the thread's queue); elsewhere as send(). How long the keys took is counted for the sender's last report.
    private static int slowSends = 0;
    private static long slowestSendMs = 0;

    private static void senderKey(KeyEvent e) {
        final long at = SystemClock.uptimeMillis();
        final Activity a = own;
        if (SECOND && a != null && a.getWindow() != null) {
            final KeyEvent k = fromKeyboard(e);
            a.runOnUiThread(() -> {
                try {
                    if (a.getWindow() != null)
                        a.getWindow().getDecorView().dispatchKeyEvent(k);
                } catch (Exception x) {
                    Log.w("Quillbinder", "test key sender: " + x);
                }
            });
        } else {
            send(e);
        }
        final long took = SystemClock.uptimeMillis() - at;
        if (took > 200)
            slowSends++;
        slowestSendMs = Math.max(slowestSendMs, took);
    }

    // waits until the window's thread has handled every key handed to it (at most the given seconds); its wait in ms, -1 when the time
    // ran out, 0 outside a second process
    private static long drainWindowThread(int seconds) {
        final Activity a = own;
        if (!SECOND || a == null)
            return 0;
        final long at = SystemClock.uptimeMillis();
        final CountDownLatch done = new CountDownLatch(1);
        a.runOnUiThread(done::countDown);
        try {
            return done.await(seconds, TimeUnit.SECONDS) ? SystemClock.uptimeMillis() - at : -1;
        } catch (InterruptedException x) {
            return -1;
        }
    }

    private static boolean chord(String chord) {
        String[] parts = chord.split("\\+");
        int code = codeOf(parts[parts.length - 1]);
        if (code == KeyEvent.KEYCODE_UNKNOWN)
            return false;
        int meta = 0;
        List<Integer> mods = new ArrayList<>();
        for (int i = 0; i < parts.length - 1; i++) {
            switch (parts[i].toLowerCase()) {
                case "ctrl": case "control": meta |= KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON; mods.add(KeyEvent.KEYCODE_CTRL_LEFT); break;
                case "shift": meta |= KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON; mods.add(KeyEvent.KEYCODE_SHIFT_LEFT); break;
                case "alt": meta |= KeyEvent.META_ALT_ON | KeyEvent.META_ALT_LEFT_ON; mods.add(KeyEvent.KEYCODE_ALT_LEFT); break;
                case "super": case "meta": meta |= KeyEvent.META_META_ON | KeyEvent.META_META_LEFT_ON; mods.add(KeyEvent.KEYCODE_META_LEFT); break;
                default: return false;
            }
        }
        long down = SystemClock.uptimeMillis();
        int held = 0;
        for (int m : mods) {
            send(new KeyEvent(down, down, KeyEvent.ACTION_DOWN, m, 0, held | metaOf(m)));
            held |= metaOf(m);
        }
        send(new KeyEvent(down, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, code, 0, meta));
        send(new KeyEvent(down, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, code, 0, meta));
        for (int i = mods.size() - 1; i >= 0; i--) {
            held &= ~metaOf(mods.get(i));
            send(new KeyEvent(down, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, mods.get(i), 0, held));
        }
        return true;
    }

    private static int metaOf(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_CTRL_LEFT: return KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON;
            case KeyEvent.KEYCODE_SHIFT_LEFT: return KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON;
            case KeyEvent.KEYCODE_ALT_LEFT: return KeyEvent.META_ALT_ON | KeyEvent.META_ALT_LEFT_ON;
            case KeyEvent.KEYCODE_META_LEFT: return KeyEvent.META_META_ON | KeyEvent.META_META_LEFT_ON;
            default: return 0;
        }
    }

    // (Android 0.109.0) keys are started on the worker thread and answered by a ticket (pointerState), as the pointer's steps: the
    // caller waits with its event loop running. Waiting on the event loop's own thread kept a key Android hands to Qt from being
    // taken until the wait ended (X-17's Escape and Ctrl+Shift+F11 through a second process's driver, the full run of 2026-12-20).
    private static int ticketed(Callable<Boolean> job) {
        final int t = tickets.incrementAndGet();
        states.put(t, 0);
        worker.submit(() -> {
            boolean ok;
            try {
                ok = job.call();
            } catch (Exception e) {
                Log.w("Quillbinder", "test input: " + e);
                ok = false;
            }
            states.put(t, ok ? 1 : 2);
        });
        return t;
    }

    /** One key down or up (Android's key code), with the modifier keys held so far (the system test's fake input, X-17 and X-18). */
    public static int keyStart(int code, boolean down) {
        return ticketed(() -> {
            int m = metaOf(code);
            if (down)
                keyMeta |= m;
            else
                keyMeta &= ~m;
            long now = SystemClock.uptimeMillis();
            send(new KeyEvent(now, now, down ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, code, 0, keyMeta));
            return true;
        });
    }

    /** The chords one after the other ("ctrl+s", "Return", "shift+Tab"); its state is 2 when one was not sent. */
    public static int keysStart(String[] chords) {
        return ticketed(() -> {
            boolean all = true;
            for (String c : chords) {
                try {
                    all &= chord(c);
                } catch (Exception e) {
                    Log.w("Quillbinder", "test keys: " + c + ": " + e);
                    all = false;
                }
            }
            return all;
        });
    }

    // a character as the virtual keyboard types it: its key and whether shift is down; null when it has none. (Android 0.109.0)
    // Also null for a character that needs another modifier or a dead key first: the key alone typed another letter ("ß" as
    // Alt+S became "s", "ä" through a dead key vanished; X-02, the run of 2026-12-20 on 7dae8d4), so it is left out and noted as
    // the characters without a key are ("x" in the log).
    private static int[] keyOf(KeyCharacterMap map, char c) {
        KeyEvent[] events = map.getEvents(new char[] {c});
        if (events == null)
            return null;
        final int shiftOnly = KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON | KeyEvent.META_SHIFT_RIGHT_ON;
        int[] found = null;
        for (KeyEvent e : events) {
            if (e.getAction() != KeyEvent.ACTION_DOWN || KeyEvent.isModifierKey(e.getKeyCode()))
                continue;
            if (found != null || (e.getMetaState() & ~shiftOnly) != 0)
                return null;
            found = new int[] {e.getKeyCode(), (e.getMetaState() & KeyEvent.META_SHIFT_ON) != 0 ? 1 : 0};
        }
        return found;
    }

    /**
     * The typing gate's sender (tests/crashsafe/sender.py, its rules): the text of textFile at the rhythm of a profile (slow, fast,
     * wpmN) for `seconds`, then `burst` keys as fast as they go; the log as sender.py writes it ("k <index> <ns>", "b <index> <ns>",
     * "x <index> <code>", "end <sent>"; the time is System.nanoTime(), the monotonic clock the program's steady clock reads). It ends
     * early when stopFile appears.
     */
    public static boolean startSender(String textFile, String logFile, String stopFile, String profile, int seconds, long seed, int burst,
                                      double startDelay) {
        if (senderRunning)
            return false;
        final java.io.File stop = new java.io.File(stopFile);
        stop.delete();
        senderStop = false;
        senderRunning = true;
        slowSends = 0;
        slowestSendMs = 0;
        worker.submit(() -> {
            try (BufferedWriter log = new BufferedWriter(new OutputStreamWriter(new FileOutputStream(logFile), StandardCharsets.UTF_8))) {
                String text = new String(Files.readAllBytes(Paths.get(textFile)), StandardCharsets.UTF_8);
                KeyCharacterMap map = KeyCharacterMap.load(KeyCharacterMap.VIRTUAL_KEYBOARD);
                double mean, sd, roll, ovMean, ovSd, minGap = profile.startsWith("wpm") ? 0.015 : 0.060;
                if (profile.startsWith("wpm")) {
                    double gap = 60.0 / (Double.parseDouble(profile.substring(3)) * 5.0);
                    mean = gap; sd = gap * 0.1; roll = 0.50; ovMean = Math.min(0.030, gap * 0.4); ovSd = 0.010;
                } else if (profile.equals("slow")) {
                    mean = 0.481; sd = 0.123; roll = 0.08; ovMean = 0.030; ovSd = 0.015;
                } else {
                    mean = 0.122; sd = 0.012; roll = 0.50; ovMean = 0.030; ovSd = 0.015;
                }
                List<int[]> keys = new ArrayList<>();   // index, key, shift
                for (int i = 0; i < text.length(); i++) {
                    char c = text.charAt(i);
                    int[] k = c == '\n' ? new int[] {KeyEvent.KEYCODE_ENTER, 0} : keyOf(map, c);
                    if (k == null) {
                        log.write("x " + i + " " + (int) c + "\n");
                        continue;
                    }
                    keys.add(new int[] {i, k[0], k[1]});
                }
                log.write("m 0\nd \n");
                log.flush();
                Random rnd = new Random(seed);
                SystemClock.sleep((long) (startDelay * 1000));
                long t0 = System.nanoTime();
                double t = 0;
                long downAt = SystemClock.uptimeMillis();
                boolean shift = false;
                long[] held = null;   // key, release time (ns from t0)
                int k = 0, n = 0;
                final int shiftMeta = KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON;
                while (k < keys.size() && t < seconds && !stopped(stop)) {
                    int[] key = keys.get(k);
                    int[] next = k + 1 < keys.size() ? keys.get(k + 1) : null;
                    double gap = Math.max(minGap, mean + sd * rnd.nextGaussian());
                    boolean sh = key[2] == 1;
                    if (sh != shift) {
                        if (held != null) {
                            waitUntil(t0, Math.min(held[1] / 1e9, t - 0.010));
                            senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, (int) held[0], 0, shift ? shiftMeta : 0));
                            held = null;
                        }
                        waitUntil(t0, t - 0.015);
                        senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), sh ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP,
                                KeyEvent.KEYCODE_SHIFT_LEFT, 0, sh ? shiftMeta : 0));
                        shift = sh;
                    }
                    waitUntil(t0, t);
                    senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, key[1], 0, shift ? shiftMeta : 0));
                    log.write("k " + key[0] + " " + System.nanoTime() + "\n");
                    log.flush();
                    n++;
                    if (held != null) {
                        waitUntil(t0, held[1] / 1e9);
                        senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, (int) held[0], 0, shift ? shiftMeta : 0));
                        held = null;
                    }
                    boolean rollover = next != null && next[2] == key[2] && next[1] != key[1] && rnd.nextDouble() < roll;
                    if (rollover) {
                        double overlap = Math.min(0.100, Math.max(0.005, ovMean + ovSd * rnd.nextGaussian()));
                        held = new long[] {key[1], (long) ((t + gap + overlap) * 1e9)};
                    } else {
                        waitUntil(t0, t + Math.min(0.080, gap * 0.5));
                        senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, key[1], 0, shift ? shiftMeta : 0));
                    }
                    t += gap;
                    k++;
                }
                if (held != null)
                    senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, (int) held[0], 0, shift ? shiftMeta : 0));
                if (shift) {
                    senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, KeyEvent.KEYCODE_SHIFT_LEFT, 0, 0));
                    shift = false;
                }
                SystemClock.sleep(1500);
                int b = 0;
                while (k < keys.size() && b < burst && !stopped(stop)) {
                    int[] key = keys.get(k);
                    int meta = key[2] == 1 ? shiftMeta : 0;
                    if (key[2] == 1)
                        senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_SHIFT_LEFT, 0, meta));
                    senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, key[1], 0, meta));
                    log.write("b " + key[0] + " " + System.nanoTime() + "\n");
                    senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, key[1], 0, meta));
                    if (key[2] == 1)
                        senderKey(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, KeyEvent.KEYCODE_SHIFT_LEFT, 0, 0));
                    b++;
                    k++;
                }
                final long drained = drainWindowThread(300);
                Log.w("Quillbinder", "test key sender: " + (n + b) + " keys, " + slowSends + " sends over 200 ms, the slowest "
                                     + slowestSendMs + " ms" + (SECOND ? ", the window's thread done with them " + (drained < 0
                                     ? "not within 300 s" : "after " + drained + " ms") : ""));
                log.write("end " + (n + b) + "\n");
                log.flush();   // (the last line out before the file is closed)
            } catch (Exception e) {
                Log.w("Quillbinder", "test key sender: " + e);
            } finally {
                senderRunning = false;
            }
        });
        return true;
    }

    // (a request to end: stopSender, or the stop file, which the system test's stand-in for the sender's process makes when it is ended)
    private static boolean stopped(java.io.File stop) {
        if (!senderStop && stop.exists())
            senderStop = true;
        return senderStop;
    }

    private static void waitUntil(long t0, double seconds) {
        long until = t0 + (long) (seconds * 1e9);
        long now;
        while ((now = System.nanoTime()) < until - 1000000 && !senderStop)
            SystemClock.sleep(Math.max(1, (until - now) / 1000000 - 1));
    }

    public static boolean senderRunning() {
        return senderRunning;
    }

    /** Ends the sender (keys still down are let go first, by its own end). */
    public static void stopSender() {
        senderStop = true;
    }

    // (Android 0.109.0) Android 16 refuses an app's own pointer events (Instrumentation.sendPointerSync: "Injecting input events
    // requires the caller ... to have the INJECT_EVENTS permission", every pointer event of the full system test of 2026-12-19,
    // in the app's own window too; most key events into the focused window still went through). The pointer's steps are given to
    // the window's views of the process that shows it, on its activity's thread, as Android's input path hands a mouse's events
    // to a window once its dispatcher has chosen it (a touch-type event to dispatchTouchEvent, a hover or wheel event to
    // dispatchGenericMotionEvent, in the window's own coordinates): what Qt's view of the window receives from a writer's mouse.
    // A second process's driver (tests/crashsafe/driver.cpp) starts them there; the case waits for the ticket's state.
    private static final AtomicInteger tickets = new AtomicInteger();
    private static final ConcurrentHashMap<Integer, Integer> states = new ConcurrentHashMap<>();

    /** This process's window has the focus (it is the one in front that a writer's mouse would reach). */
    public static boolean inFront(Activity a) {
        return a != null && a.hasWindowFocus();
    }

    /**
     * A mouse (as the emulator's mouse is one): "move x y", "down b", "up b", "click b", "sleep ms", "scroll n" (b: 1 left, 2 middle,
     * 3 right), "keydown ctrl|shift|alt", "keyup ...", "tap x y ms" (a finger), "stroke ..." (a finger, a pen or a mouse on its
     * way, stroke()), "pinch ..." (two fingers, pinch()); x and y in the screen's pixels. Started on the worker thread; the answer is
     * a ticket for pointerState.
     */
    public static int pointerStart(final Activity a, final String[] steps) {
        return ticketed(() -> runPointer(a, steps));
    }

    /** 0 while the steps run, 1 when every event reached the window, 2 when one did not (and then forgets the ticket). */
    public static int pointerState(int ticket) {
        Integer s = states.get(ticket);
        if (s == null)
            return 2;
        if (s != 0)
            states.remove(ticket);
        return s;
    }

    private static boolean runPointer(Activity a, String[] steps) {
        float x = pointerX, y = pointerY;
        int buttons = pointerButtons;
        long down = pointerButtons != 0 ? pointerDown : SystemClock.uptimeMillis();
        boolean ok = true;
        for (String s : steps) {
            String[] w = s.trim().split("\\s+");
            try {
                switch (w[0]) {
                    case "move":
                        x = Float.parseFloat(w[1]);
                        y = Float.parseFloat(w[2]);
                        ok &= pointer(a, buttons != 0 ? MotionEvent.ACTION_MOVE : MotionEvent.ACTION_HOVER_MOVE, x, y, buttons, down);
                        break;
                    case "down": case "up": case "click": {
                        int b = buttonOf(Integer.parseInt(w.length > 1 ? w[1] : "1"));
                        if (!w[0].equals("up")) {
                            down = SystemClock.uptimeMillis();
                            buttons |= b;
                            ok &= pointer(a, MotionEvent.ACTION_DOWN, x, y, buttons, down);
                        }
                        if (!w[0].equals("down")) {
                            buttons &= ~b;
                            ok &= pointer(a, MotionEvent.ACTION_UP, x, y, buttons, down);
                        }
                        break;
                    }
                    case "sleep":
                        SystemClock.sleep((long) Float.parseFloat(w[1]));
                        break;
                    case "scroll":
                        ok &= scroll(a, x, y, Float.parseFloat(w[1]));
                        break;
                    case "tap":
                        // (Android 0.109.2, A-W05) a finger's tap at x, y that lasts so many ms, as a hand gives it: it trembles
                        // by a pixel or two all the while (Android's own "input tap" goes down and up at once and never moves)
                        ok &= tap(a, Float.parseFloat(w[1]), Float.parseFloat(w[2]), Long.parseLong(w[3]));
                        break;
                    case "stroke":
                        ok &= stroke(a, w);
                        break;
                    case "pinch":
                        ok &= pinch(a, w);
                        break;
                    case "keydown": case "keyup": {
                        // a modifier key held over the pointer's steps (Ctrl or Shift with a click), into the same window
                        int code = w[1].equals("ctrl") ? KeyEvent.KEYCODE_CTRL_LEFT : w[1].equals("shift") ? KeyEvent.KEYCODE_SHIFT_LEFT
                                 : w[1].equals("alt") ? KeyEvent.KEYCODE_ALT_LEFT : KeyEvent.KEYCODE_UNKNOWN;
                        boolean isDown = w[0].equals("keydown");
                        int m = metaOf(code);
                        if (isDown)
                            keyMeta |= m;
                        else
                            keyMeta &= ~m;
                        long now = SystemClock.uptimeMillis();
                        ok &= onUiThread(a, decor -> decor.dispatchKeyEvent(new KeyEvent(now, now, isDown ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP,
                                                                                         code, 0, keyMeta)));
                        break;
                    }
                    default:
                        ok = false;
                }
            } catch (Exception e) {
                Log.w("Quillbinder", "test mouse: " + s + ": " + e);
                ok = false;
            }
        }
        pointerX = x;
        pointerY = y;
        pointerButtons = buttons;
        pointerDown = down;
        return ok;
    }

    private interface ToWindow {
        void give(View decor);
    }

    // one event into the window's views on the activity's thread; false when it could not be given (no window, a thread that did
    // not answer in 10 s)
    private static boolean onUiThread(Activity a, ToWindow job) {
        if (a == null || a.getWindow() == null)
            return false;
        final CountDownLatch done = new CountDownLatch(1);
        final boolean[] given = {false};
        a.runOnUiThread(() -> {
            try {
                job.give(a.getWindow().getDecorView());
                given[0] = true;
            } catch (Exception e) {
                Log.w("Quillbinder", "test pointer: " + e);
            } finally {
                done.countDown();
            }
        });
        try {
            return done.await(10, TimeUnit.SECONDS) && given[0];
        } catch (InterruptedException e) {
            return false;
        }
    }

    // (Android 0.111.0) a finger's tap goes on while the window is still busy with the touch: its events wait in the row, as Android's do.
    // Given one by one, each after the window had taken in the one before, a tap of 60 ms on selected text lasted 600 on a slow emulated
    // tablet, and Android took it for a long press (A-T01, A-T05 and A-T06 in the runs 51986926243 and 52005267508).
    private static boolean dontWait = false;           // (the worker thread's)

    // a motion event of the screen's pixels into the window's own coordinates, to the views as Android's input path gives it
    private static boolean give(Activity a, MotionEvent e) {
        final int action = e.getActionMasked();
        final boolean touchType = action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_MOVE
                                  || action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_POINTER_DOWN
                                  || action == MotionEvent.ACTION_POINTER_UP;
        if (dontWait) {
            if (a == null || a.getWindow() == null)
                return false;
            a.runOnUiThread(() -> {
                try {
                    final View decor = a.getWindow().getDecorView();
                    int[] at = new int[2];
                    decor.getLocationOnScreen(at);
                    e.offsetLocation(-at[0], -at[1]);
                    decor.dispatchTouchEvent(e);
                } catch (Exception x) {
                    Log.w("Quillbinder", "test pointer: " + x);
                } finally {
                    e.recycle();
                }
            });
            return true;
        }
        try {
            return onUiThread(a, decor -> {
                int[] at = new int[2];
                decor.getLocationOnScreen(at);
                e.offsetLocation(-at[0], -at[1]);
                if (touchType)
                    decor.dispatchTouchEvent(e);
                else
                    decor.dispatchGenericMotionEvent(e);
            });
        } finally {
            e.recycle();
        }
    }

    private static int buttonOf(int n) {
        return n == 3 ? MotionEvent.BUTTON_SECONDARY : n == 2 ? MotionEvent.BUTTON_TERTIARY : MotionEvent.BUTTON_PRIMARY;
    }

    // (the buttons that are down go with every event, as a mouse's do: MotionEvent's button press and release events need its action
    // button, which apps cannot set)
    private static boolean pointer(Activity a, int action, float x, float y, int buttons, long down) {
        MotionEvent.PointerProperties[] pp = {new MotionEvent.PointerProperties()};
        pp[0].id = 0;
        pp[0].toolType = MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords[] pc = {new MotionEvent.PointerCoords()};
        pc[0].x = x;
        pc[0].y = y;
        pc[0].pressure = (buttons != 0) ? 1f : 0f;
        pc[0].size = 1f;
        // (the modifier keys held: Ctrl or Shift with a click, as a writer's mouse and keyboard give them)
        return give(a, MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, 1, pp, pc, keyMeta, buttons, 1f, 1f, 0, 0,
                                          InputDevice.SOURCE_MOUSE, 0));
    }

    private static boolean tap(Activity a, float x, float y, long ms) {
        final long down = SystemClock.uptimeMillis();
        boolean ok = finger(a, MotionEvent.ACTION_DOWN, x, y, down);
        for (int i = 0; SystemClock.uptimeMillis() - down < ms; ++i) {
            SystemClock.sleep(12);
            ok &= finger(a, MotionEvent.ACTION_MOVE, x + (i % 3) - 1, y + (i % 2), down);
        }
        return finger(a, MotionEvent.ACTION_UP, x, y, down) && ok;
    }

    private static long strokeDown = 0;                 // when the finger, the pen or the button of the last stroke went down
    private static boolean penNear = false;             // the pen hovers over the screen

    /**
     * (Android 0.109.2) one way of a hand: "stroke tool what ms x0 y0 x1 y1 ...". tool: finger, pen, mouse or button2 (the
     * mouse's right button, or the pen with its side button held: pen2). what: any of d (goes down at the first point), u (goes up
     * at the last one), m (goes on, held down) or h alone (over the screen without touching it: a pen or a mouse; hx: and the pen
     * leaves). The points are passed at an even pace in ms milliseconds, with an event every 8 ms as a tablet's digitizer gives them (a
     * mouse: only while it moves).
     */
    private static boolean stroke(Activity a, String[] w) {
        if (!w[1].equals("finger") || !w[2].equals("du") || Long.parseLong(w[3]) >= 350)
            return strokeOf(a, w);
        boolean ok;
        dontWait = true;
        try {
            ok = strokeOf(a, w);
        } finally {
            dontWait = false;
        }
        return onUiThread(a, decor -> { }) && ok;       // (the tap is over when the window has all of it)
    }

    private static boolean strokeOf(Activity a, String[] w) {
        final boolean pen = w[1].startsWith("pen"), touch = w[1].equals("finger");
        final int button = w[1].endsWith("2") ? (pen ? MotionEvent.BUTTON_STYLUS_PRIMARY : MotionEvent.BUTTON_SECONDARY)
                                              : (pen || touch ? 0 : MotionEvent.BUTTON_PRIMARY);
        final String what = w[2];
        final long ms = Long.parseLong(w[3]);
        final int n = (w.length - 4) / 2;
        final float[] x = new float[n], y = new float[n];
        for (int i = 0; i < n; ++i) {
            x[i] = Float.parseFloat(w[4 + 2 * i]);
            y[i] = Float.parseFloat(w[5 + 2 * i]);
        }
        final boolean hover = what.startsWith("h");
        float lastX = x[0], lastY = y[0];
        boolean ok = true;
        final long from = SystemClock.uptimeMillis();
        if (hover && pen && !penNear) {
            ok &= hand(a, pen, touch, MotionEvent.ACTION_HOVER_ENTER, x[0], y[0], 0, 0);
            penNear = true;
        }
        if (what.contains("d")) {
            if (penNear)
                ok &= hand(a, pen, touch, MotionEvent.ACTION_HOVER_EXIT, x[0], y[0], 0, 0);
            penNear = false;
            strokeDown = from;
            ok &= hand(a, pen, touch, MotionEvent.ACTION_DOWN, x[0], y[0], button, 0.3f);
        }
        for (;;) {
            SystemClock.sleep(8);
            final long t = SystemClock.uptimeMillis() - from;
            if (t >= ms)
                break;
            final float at = n > 1 ? (float) t / ms * (n - 1) : 0;
            final int i = Math.min((int) at, Math.max(0, n - 2));
            final float f = at - i;
            final float px = n > 1 ? x[i] + (x[i + 1] - x[i]) * f : x[0], py = n > 1 ? y[i] + (y[i + 1] - y[i]) * f : y[0];
            if (!pen && !touch && Math.round(px) == Math.round(lastX) && Math.round(py) == Math.round(lastY))
                continue; // (a mouse that lies still says nothing; a finger and a pen are never still)
            lastX = px;
            lastY = py;
            ok &= hand(a, pen, touch, hover ? MotionEvent.ACTION_HOVER_MOVE : MotionEvent.ACTION_MOVE, px, py, hover ? 0 : button,
                       hover ? 0 : 0.35f + 0.25f * (float) Math.sin(Math.PI * t / Math.max(1, ms)));
        }
        if (what.contains("u")) {
            // (the last place first, as a move: a hand that lifts has been there)
            ok &= hand(a, pen, touch, MotionEvent.ACTION_MOVE, x[n - 1], y[n - 1], button, 0.3f);
            ok &= hand(a, pen, touch, MotionEvent.ACTION_UP, x[n - 1], y[n - 1], 0, 0);
        } else if (what.equals("hx") && penNear) {
            ok &= hand(a, pen, touch, MotionEvent.ACTION_HOVER_EXIT, x[n - 1], y[n - 1], 0, 0);
            penNear = false;
        } else {
            ok &= hand(a, pen, touch, hover ? MotionEvent.ACTION_HOVER_MOVE : MotionEvent.ACTION_MOVE, x[n - 1], y[n - 1], hover ? 0 : button,
                       hover ? 0 : 0.4f);
        }
        return ok;
    }

    private static boolean hand(Activity a, boolean pen, boolean touch, int action, float x, float y, int buttons, float pressure) {
        MotionEvent.PointerProperties[] pp = {new MotionEvent.PointerProperties()};
        pp[0].id = 0;
        pp[0].toolType = pen ? MotionEvent.TOOL_TYPE_STYLUS : touch ? MotionEvent.TOOL_TYPE_FINGER : MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords[] pc = {new MotionEvent.PointerCoords()};
        pc[0].x = x;
        pc[0].y = y;
        pc[0].pressure = pen || touch ? pressure : (buttons != 0 ? 1f : 0f);
        pc[0].size = touch ? 0.1f : 0.01f;
        if (touch) {   // (a fingertip's touch is about 7 mm by 6 mm: 75 by 65 pixels at 273 a inch)
            pc[0].touchMajor = pc[0].toolMajor = 75;
            pc[0].touchMinor = pc[0].toolMinor = 65;
        } else if (pen) {
            pc[0].setAxisValue(MotionEvent.AXIS_TILT, 0.6f);
            pc[0].setAxisValue(MotionEvent.AXIS_DISTANCE, pressure > 0 ? 0f : 1f);
        }
        final int source = pen ? InputDevice.SOURCE_STYLUS | InputDevice.SOURCE_TOUCHSCREEN
                               : touch ? InputDevice.SOURCE_TOUCHSCREEN : InputDevice.SOURCE_MOUSE;
        final long now = SystemClock.uptimeMillis();
        final boolean over = action == MotionEvent.ACTION_HOVER_MOVE || action == MotionEvent.ACTION_HOVER_ENTER
                             || action == MotionEvent.ACTION_HOVER_EXIT;
        return give(a, MotionEvent.obtain(over ? now : strokeDown, now, action, 1, pp, pc, keyMeta, buttons, 1f, 1f, 0, 0, source, 0));
    }

    /**
     * (Android 0.116.0, A-W16) two fingers: "pinch ms ax ay bx by ax2 ay2 bx2 by2": the first goes down at a, the second at b a moment
     * later, both move to their second place in ms milliseconds, rest there, and go up one after the other, as a hand's do.
     */
    private static boolean pinch(Activity a, String[] w) {
        final long ms = Long.parseLong(w[1]);
        final float[] p = new float[8];
        for (int i = 0; i < 8; ++i)
            p[i] = Float.parseFloat(w[2 + i]);
        final int second = 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT;
        strokeDown = SystemClock.uptimeMillis();
        boolean ok = fingers(a, MotionEvent.ACTION_DOWN, 1, p[0], p[1], 0, 0);
        SystemClock.sleep(24);
        ok &= fingers(a, MotionEvent.ACTION_POINTER_DOWN | second, 2, p[0], p[1], p[2], p[3]);
        final long from = SystemClock.uptimeMillis();
        for (;;) {
            SystemClock.sleep(8);
            final float f = Math.min(1f, (float) (SystemClock.uptimeMillis() - from) / Math.max(1, ms));
            ok &= fingers(a, MotionEvent.ACTION_MOVE, 2, p[0] + (p[4] - p[0]) * f, p[1] + (p[5] - p[1]) * f,
                          p[2] + (p[6] - p[2]) * f, p[3] + (p[7] - p[3]) * f);
            if (f >= 1f)
                break;
        }
        SystemClock.sleep(60);
        ok &= fingers(a, MotionEvent.ACTION_POINTER_UP | second, 2, p[4], p[5], p[6], p[7]);
        SystemClock.sleep(16);
        return fingers(a, MotionEvent.ACTION_UP, 1, p[4], p[5], 0, 0) && ok;
    }

    private static boolean fingers(Activity a, int action, int n, float x0, float y0, float x1, float y1) {
        MotionEvent.PointerProperties[] pp = new MotionEvent.PointerProperties[n];
        MotionEvent.PointerCoords[] pc = new MotionEvent.PointerCoords[n];
        for (int i = 0; i < n; ++i) {
            pp[i] = new MotionEvent.PointerProperties();
            pp[i].id = i;
            pp[i].toolType = MotionEvent.TOOL_TYPE_FINGER;
            pc[i] = new MotionEvent.PointerCoords();
            pc[i].x = i == 0 ? x0 : x1;
            pc[i].y = i == 0 ? y0 : y1;
            pc[i].pressure = 0.6f;
            pc[i].size = 0.1f;
        }
        return give(a, MotionEvent.obtain(strokeDown, SystemClock.uptimeMillis(), action, n, pp, pc, 0, 0, 1f, 1f, 0, 0,
                                          InputDevice.SOURCE_TOUCHSCREEN, 0));
    }

    private static boolean finger(Activity a, int action, float x, float y, long down) {
        MotionEvent.PointerProperties[] pp = {new MotionEvent.PointerProperties()};
        pp[0].id = 0;
        pp[0].toolType = MotionEvent.TOOL_TYPE_FINGER;
        MotionEvent.PointerCoords[] pc = {new MotionEvent.PointerCoords()};
        pc[0].x = x;
        pc[0].y = y;
        pc[0].pressure = 0.6f;
        pc[0].size = 0.1f;
        return give(a, MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, 1, pp, pc, 0, 0, 1f, 1f, 0, 0,
                                          InputDevice.SOURCE_TOUCHSCREEN, 0));
    }

    private static boolean scroll(Activity a, float x, float y, float amount) {
        MotionEvent.PointerProperties[] pp = {new MotionEvent.PointerProperties()};
        pp[0].toolType = MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords[] pc = {new MotionEvent.PointerCoords()};
        pc[0].x = x;
        pc[0].y = y;
        pc[0].setAxisValue(MotionEvent.AXIS_VSCROLL, amount);
        long now = SystemClock.uptimeMillis();
        return give(a, MotionEvent.obtain(now, now, MotionEvent.ACTION_SCROLL, 1, pp, pc, keyMeta, 0, 1f, 1f, 0, 0, InputDevice.SOURCE_MOUSE, 0));
    }
}
