#!/usr/bin/env python3
"""Key log of the system test (X-02): the key presses the X server delivers to one window.

Selects KeyPress on the window (several clients may do so beside the program that owns it) and writes one line per press
that gives text: "<monotonic ns> <keycode> <state> <text as hex code points>", until it is ended (SIGTERM). The case
compares it with what the sender sent and what the program saved: a key the server never delivered to the program's
window is the environment's; a key it delivered that is missing from the saved text is the program's.

  keylog.py --window <decimal window id> --out FILE
"""
import argparse
import ctypes
import os
import select
import signal
import sys
import time

KEY_PRESS = 2
KEY_PRESS_MASK = 1 << 0


class XKeyEvent(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                ("display", ctypes.c_void_p), ("window", ctypes.c_ulong), ("root", ctypes.c_ulong),
                ("subwindow", ctypes.c_ulong), ("time", ctypes.c_ulong), ("x", ctypes.c_int), ("y", ctypes.c_int),
                ("x_root", ctypes.c_int), ("y_root", ctypes.c_int), ("state", ctypes.c_uint), ("keycode", ctypes.c_uint),
                ("same_screen", ctypes.c_int)]


class XEvent(ctypes.Union):
    _fields_ = [("type", ctypes.c_int), ("xkey", XKeyEvent), ("pad", ctypes.c_long * 24)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--window", required=True, type=int)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    x11 = ctypes.CDLL("libX11.so.6")
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XSelectInput.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_long]
    x11.XPending.argtypes = [ctypes.c_void_p]
    x11.XNextEvent.argtypes = [ctypes.c_void_p, ctypes.POINTER(XEvent)]
    x11.XFlush.argtypes = [ctypes.c_void_p]
    x11.XConnectionNumber.argtypes = [ctypes.c_void_p]
    x11.XLookupString.argtypes = [ctypes.POINTER(XKeyEvent), ctypes.c_char_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p]
    dpy = x11.XOpenDisplay(None)
    if not dpy:
        print("no X display", file=sys.stderr)
        return 2
    x11.XSelectInput(dpy, a.window, KEY_PRESS_MASK)
    x11.XFlush(dpy)
    out = open(a.out, "w", encoding="utf-8", buffering=1)
    stop = []
    signal.signal(signal.SIGTERM, lambda *_: stop.append(1))
    fd = x11.XConnectionNumber(dpy)
    ev = XEvent()
    buf = ctypes.create_string_buffer(16)
    out.write("start %d\n" % time.monotonic_ns())
    while not stop:
        if not x11.XPending(dpy):
            try:
                select.select([fd], [], [], 0.2)
            except InterruptedError:
                pass
            continue
        x11.XNextEvent(dpy, ctypes.byref(ev))
        now = time.monotonic_ns()
        if ev.type != KEY_PRESS:
            continue
        n = x11.XLookupString(ctypes.byref(ev.xkey), buf, 15, None, None)
        raw = buf.raw[:n] if n > 0 else b""
        try:
            text = raw.decode("utf-8")   # (Xlib gives UTF-8 in a UTF-8 locale, Latin-1 otherwise)
        except UnicodeDecodeError:
            text = raw.decode("latin-1")
        if text:
            out.write("%d %d %d %s\n" % (now, ev.xkey.keycode, ev.xkey.state, ",".join("%x" % ord(c) for c in text)))
    out.write("end\n")
    out.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
