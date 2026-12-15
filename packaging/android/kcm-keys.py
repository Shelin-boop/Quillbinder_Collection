#!/usr/bin/env python3
"""A physical keyboard with a layout of Android's own on the emulated tablet (Android 0.106.0, the German half of S-W17).

Android gives a physical keyboard's layout from its settings (or the input method's language); the system test cannot choose it
there. The emulator's "AT Translated Set 2 keyboard" takes a key character map of its own from /data/system/devices/keychars,
so this tool makes one: Android's generic map with the layout's overlay laid over it (both read from the tablet: Generic.kcm and
the layout's file of InputDevices.apk), and the plan of the keys the case types through that keyboard's device node.

  kcm-keys.py merge <Generic.kcm> <keyboard_layout_xx.kcm> <out.kcm>
  kcm-keys.py plan <merged.kcm> <Generic.kl> <out.sh> <out.expected> <device node>

The plan, as keys.py's for Linux: the main block (every key of the letters' rows alone, with Shift, with AltGr: what the map
gives), a line per dead key with the vowels after it, then "ad!" (the letters' own keys). <out.sh> sends it with sendevent
(as root on the tablet); <out.expected> is the text the editor must show. Written for the system test only.
"""
import re
import sys
import unicodedata

KEY_LEFTSHIFT, KEY_RIGHTALT, KEY_SPACE, KEY_ENTER = 42, 100, 57, 28
# the keys of the main block, by Android's key code names, in the order of their rows (the number row, then the three letter rows)
ROWS = ["GRAVE", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "MINUS", "EQUALS",
        "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "LEFT_BRACKET", "RIGHT_BRACKET",
        "A", "S", "D", "F", "G", "H", "J", "K", "L", "SEMICOLON", "APOSTROPHE", "BACKSLASH",
        "Z", "X", "C", "V", "B", "N", "M", "COMMA", "PERIOD", "SLASH", "PLUS"]


def blocks(text):
    """(header lines, {key name: block text}, [key names in order]) of a .kcm file"""
    header, found, order = [], {}, []
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        m = re.match(r"\s*key\s+(\S+)\s*\{", line)
        if m:
            body = [line]
            depth = line.count("{") - line.count("}")
            while depth > 0 and i + 1 < len(lines):
                i += 1
                body.append(lines[i])
                depth += lines[i].count("{") - lines[i].count("}")
            found[m.group(1)] = "\n".join(body)
            order.append(m.group(1))
        elif re.match(r"\s*(type|map)\s", line):
            header.append(line.strip())
        i += 1
    return header, found, order


def merge(generic, overlay, out):
    gh, gb, go = blocks(open(generic, encoding="utf-8").read())
    oh, ob, oo = blocks(open(overlay, encoding="utf-8").read())
    lines = ["# made by packaging/android/kcm-keys.py: " + generic.split("/")[-1] + " with " + overlay.split("/")[-1] + " over it",
             "type FULL", ""]
    lines += [h for h in oh if h.startswith("map ")]
    lines.append("")
    for k in go:
        lines.append(ob.get(k, gb[k]))
    for k in oo:
        if k not in gb:
            lines.append(ob[k])
    open(out, "w", encoding="utf-8").write("\n".join(lines) + "\n")


def char_of(value):
    """a character of a .kcm value ('a', '\\u00e4', '\\''), or None for a behavior (fallback, none)"""
    value = value.strip()
    m = re.match(r"^'(.*)'$", value)
    if not m:
        return None
    v = m.group(1)
    if v.startswith("\\u"):
        return chr(int(v[2:6], 16))
    if v.startswith("\\"):
        return {"n": "\n", "t": "\t", "\\": "\\", "'": "'", '"': '"', "0": None}.get(v[1:2], v[1:2])
    return v


def outputs(block):
    """{"base": c, "shift": c, "ralt": c} of a key's block"""
    got = {}
    for line in block.splitlines()[1:]:
        m = re.match(r"\s*([a-z+, ]+):\s*(.+?)\s*$", line)
        if not m:
            continue
        c = char_of(m.group(2))
        for state in [s.strip() for s in m.group(1).split(",")]:
            if state in ("base", "shift", "ralt", "shift+ralt") and c is not None:
                got.setdefault(state, c)
    return got


def plan(merged, layout_file, out_sh, out_expected, node):
    header, kb, _ = blocks(open(merged, encoding="utf-8").read())
    scan = {}
    for line in open(layout_file, encoding="utf-8"):
        m = re.match(r"\s*key\s+(\d+)\s+(\S+)", line)
        if m and m.group(2) not in scan:
            scan[m.group(2)] = int(m.group(1))
    for h in header:
        m = re.match(r"map\s+key\s+(\d+)\s+(\S+)", h)
        if m:
            for k, v in list(scan.items()):
                if v == int(m.group(1)):
                    del scan[k]
            scan[m.group(2)] = int(m.group(1))
    sh = ["#!/system/bin/sh", "# the keys of S-W17's German half (packaging/android/kcm-keys.py)", "N=" + node,
          "p() { sendevent $N 1 $1 $2; sendevent $N 0 0 0; }",
          "k() { [ -n \"$2\" ] && p $2 1; p $1 1; p $1 0; [ -n \"$2\" ] && p $2 0; sleep 0.03; }"]
    expected = ""
    dead = []

    def send(key, mod):
        sh.append("k %d" % scan[key] if mod is None else "k %d %d" % (scan[key], mod))

    # the main block: every key alone, with Shift, with AltGr (the dead keys go to their own lines)
    for key in ROWS:
        if key not in kb or key not in scan:
            continue
        o = outputs(kb[key])
        for state, mod in (("base", None), ("shift", KEY_LEFTSHIFT), ("ralt", KEY_RIGHTALT)):
            c = o.get(state)
            if not c or c in "\n\t":
                continue
            if unicodedata.combining(c):
                dead.append((key, mod, c))
                continue
            send(key, mod)
            expected += c
    send("SPACE", None)
    expected += " "
    sh.append("k %d" % KEY_ENTER)
    expected += "\n"
    # a line per dead key: the accent, then each vowel (what Android composes: the vowel with its accent, else both)
    for key, mod, accent in dead:
        for v in "aeiouAEIOU":
            send(key, mod)
            send(v.upper(), KEY_LEFTSHIFT if v.isupper() else None)
            composed = unicodedata.normalize("NFC", v + accent)
            expected += composed if len(composed) == 1 else unicodedata.normalize("NFC", accent) + v
        sh.append("k %d" % KEY_ENTER)
        expected += "\n"
    for key, mod, c in (("A", None, "a"), ("D", None, "d")):
        send(key, mod)
        expected += c
    o = outputs(kb["1"]) if "1" in kb else {}
    send("1", KEY_LEFTSHIFT)
    expected += o.get("shift", "!") + "\n"
    sh.append("k %d" % KEY_ENTER)
    open(out_sh, "w", encoding="utf-8").write("\n".join(sh) + "\n")
    open(out_expected, "w", encoding="utf-8").write(expected)
    print("plan: %d keys, %d dead key line(s), %d characters expected" % (sum(1 for x in sh if x.startswith("k ")), len(dead), len(expected)))


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 4 and a[0] == "merge":
        merge(a[1], a[2], a[3])
    elif len(a) == 6 and a[0] == "plan":
        plan(a[1], a[2], a[3], a[4], a[5])
    else:
        sys.exit(__doc__)
