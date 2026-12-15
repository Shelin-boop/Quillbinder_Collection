// Keys and a pointer for the system test on Android (Android 0.106.0, item 343; test builds only): what xdotool, sender.py and
// keys.py do through the X server on Linux and SendInput on Windows. An app may put input events into its own windows through
// Android's input dispatcher (Instrumentation, no permission needed for windows of its own user id), so the keys reach the program
// in a second process of the app (ChildActivity.java) or the app itself as a writer's keyboard and mouse do: through Android's
// input path into the window that has the focus. Every event is sent from one worker thread. Written for this test only.
package io.github.shelin_boop.quillbinder;

import android.app.Instrumentation;
import android.os.SystemClock;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.io.BufferedWriter;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;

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

    private static void send(KeyEvent e) {
        inst.sendKeySync(e);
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

    /** One key down or up (Android's key code), with the modifier keys held so far (the system test's fake input, X-17 and X-18). */
    public static boolean key(int code, boolean down) {
        Future<Boolean> f = worker.submit(() -> {
            int m = metaOf(code);
            if (down)
                keyMeta |= m;
            else
                keyMeta &= ~m;
            long now = SystemClock.uptimeMillis();
            send(new KeyEvent(now, now, down ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, code, 0, keyMeta | (down ? 0 : 0)));
            return true;
        });
        try {
            return f.get(30, TimeUnit.SECONDS);
        } catch (Exception e) {
            return false;
        }
    }

    /** The chords one after the other ("ctrl+s", "Return", "shift+Tab"); false when one was not sent. */
    public static boolean keys(String[] chords) {
        Future<Boolean> f = worker.submit(() -> {
            boolean all = true;
            for (String c : chords) {
                try {
                    all &= chord(c);
                } catch (Exception e) {
                    Log.w("Quillbinder", "test keys: " + c + ": " + e);
                    all = false;
                }
                SystemClock.sleep(40);
            }
            return all;
        });
        try {
            return f.get(60, TimeUnit.SECONDS);
        } catch (Exception e) {
            return false;
        }
    }

    // a character as the virtual keyboard types it: its key and whether shift is down; null when it has none
    private static int[] keyOf(KeyCharacterMap map, char c) {
        KeyEvent[] events = map.getEvents(new char[] {c});
        if (events == null)
            return null;
        for (KeyEvent e : events)
            if (e.getAction() == KeyEvent.ACTION_DOWN && !KeyEvent.isModifierKey(e.getKeyCode()))
                return new int[] {e.getKeyCode(), (e.getMetaState() & KeyEvent.META_SHIFT_ON) != 0 ? 1 : 0};
        return null;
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
                            send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, (int) held[0], 0, shift ? shiftMeta : 0));
                            held = null;
                        }
                        waitUntil(t0, t - 0.015);
                        send(new KeyEvent(downAt, SystemClock.uptimeMillis(), sh ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP,
                                KeyEvent.KEYCODE_SHIFT_LEFT, 0, sh ? shiftMeta : 0));
                        shift = sh;
                    }
                    waitUntil(t0, t);
                    send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, key[1], 0, shift ? shiftMeta : 0));
                    log.write("k " + key[0] + " " + System.nanoTime() + "\n");
                    log.flush();
                    n++;
                    if (held != null) {
                        waitUntil(t0, held[1] / 1e9);
                        send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, (int) held[0], 0, shift ? shiftMeta : 0));
                        held = null;
                    }
                    boolean rollover = next != null && next[2] == key[2] && next[1] != key[1] && rnd.nextDouble() < roll;
                    if (rollover) {
                        double overlap = Math.min(0.100, Math.max(0.005, ovMean + ovSd * rnd.nextGaussian()));
                        held = new long[] {key[1], (long) ((t + gap + overlap) * 1e9)};
                    } else {
                        waitUntil(t0, t + Math.min(0.080, gap * 0.5));
                        send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, key[1], 0, shift ? shiftMeta : 0));
                    }
                    t += gap;
                    k++;
                }
                if (held != null)
                    send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, (int) held[0], 0, shift ? shiftMeta : 0));
                if (shift) {
                    send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, KeyEvent.KEYCODE_SHIFT_LEFT, 0, 0));
                    shift = false;
                }
                SystemClock.sleep(1500);
                int b = 0;
                while (k < keys.size() && b < burst && !stopped(stop)) {
                    int[] key = keys.get(k);
                    int meta = key[2] == 1 ? shiftMeta : 0;
                    if (key[2] == 1)
                        send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_SHIFT_LEFT, 0, meta));
                    send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_DOWN, key[1], 0, meta));
                    log.write("b " + key[0] + " " + System.nanoTime() + "\n");
                    send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, key[1], 0, meta));
                    if (key[2] == 1)
                        send(new KeyEvent(downAt, SystemClock.uptimeMillis(), KeyEvent.ACTION_UP, KeyEvent.KEYCODE_SHIFT_LEFT, 0, 0));
                    b++;
                    k++;
                }
                log.write("end " + (n + b) + "\n");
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

    /**
     * A mouse (as the emulator's mouse is one): "move x y", "down b", "up b", "click b", "sleep ms", "scroll n" (b: 1 left, 2 middle,
     * 3 right); x and y in the screen's pixels. False when an event was not sent.
     */
    public static boolean mouse(String[] steps) {
        Future<Boolean> f = worker.submit(() -> {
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
                            ok &= pointer(buttons != 0 ? MotionEvent.ACTION_MOVE : MotionEvent.ACTION_HOVER_MOVE, x, y, buttons, down);
                            break;
                        case "down": case "up": case "click": {
                            int b = buttonOf(Integer.parseInt(w.length > 1 ? w[1] : "1"));
                            if (!w[0].equals("up")) {
                                down = SystemClock.uptimeMillis();
                                buttons |= b;
                                ok &= pointer(MotionEvent.ACTION_DOWN, x, y, buttons, down);
                            }
                            if (!w[0].equals("down")) {
                                buttons &= ~b;
                                ok &= pointer(MotionEvent.ACTION_UP, x, y, buttons, down);
                            }
                            break;
                        }
                        case "sleep":
                            SystemClock.sleep((long) Float.parseFloat(w[1]));
                            break;
                        case "scroll":
                            ok &= scroll(x, y, Float.parseFloat(w[1]));
                            break;
                        case "keydown": case "keyup": {
                            // a modifier key held over the pointer's steps (Ctrl or Shift with a click), on this same thread
                            int code = w[1].equals("ctrl") ? KeyEvent.KEYCODE_CTRL_LEFT : w[1].equals("shift") ? KeyEvent.KEYCODE_SHIFT_LEFT
                                     : w[1].equals("alt") ? KeyEvent.KEYCODE_ALT_LEFT : KeyEvent.KEYCODE_UNKNOWN;
                            boolean isDown = w[0].equals("keydown");
                            int m = metaOf(code);
                            if (isDown)
                                keyMeta |= m;
                            else
                                keyMeta &= ~m;
                            long now = SystemClock.uptimeMillis();
                            send(new KeyEvent(now, now, isDown ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, code, 0, keyMeta));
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
        });
        try {
            return f.get(120, TimeUnit.SECONDS);
        } catch (Exception e) {
            return false;
        }
    }

    private static int buttonOf(int n) {
        return n == 3 ? MotionEvent.BUTTON_SECONDARY : n == 2 ? MotionEvent.BUTTON_TERTIARY : MotionEvent.BUTTON_PRIMARY;
    }

    // (the buttons that are down go with every event, as a mouse's do: MotionEvent's button press and release events need its action
    // button, which apps cannot set)
    private static boolean pointer(int action, float x, float y, int buttons, long down) {
        MotionEvent.PointerProperties[] pp = {new MotionEvent.PointerProperties()};
        pp[0].id = 0;
        pp[0].toolType = MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords[] pc = {new MotionEvent.PointerCoords()};
        pc[0].x = x;
        pc[0].y = y;
        pc[0].pressure = (buttons != 0) ? 1f : 0f;
        pc[0].size = 1f;
        // (the modifier keys held through key(): Ctrl or Shift with a click, as a writer's mouse and keyboard give them)
        MotionEvent e = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, 1, pp, pc, keyMeta, buttons, 1f, 1f, 0, 0,
                InputDevice.SOURCE_MOUSE, 0);
        try {
            inst.sendPointerSync(e);
            return true;
        } catch (Exception ex) {
            Log.w("Quillbinder", "test pointer: " + ex);
            return false;
        } finally {
            e.recycle();
        }
    }

    private static boolean scroll(float x, float y, float amount) {
        MotionEvent.PointerProperties[] pp = {new MotionEvent.PointerProperties()};
        pp[0].toolType = MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords[] pc = {new MotionEvent.PointerCoords()};
        pc[0].x = x;
        pc[0].y = y;
        pc[0].setAxisValue(MotionEvent.AXIS_VSCROLL, amount);
        long now = SystemClock.uptimeMillis();
        MotionEvent e = MotionEvent.obtain(now, now, MotionEvent.ACTION_SCROLL, 1, pp, pc, keyMeta, 0, 1f, 1f, 0, 0, InputDevice.SOURCE_MOUSE, 0);
        try {
            inst.sendPointerSync(e);
            return true;
        } catch (Exception ex) {
            return false;
        } finally {
            e.recycle();
        }
    }
}
