#!/usr/bin/env python3
"""rc8 (item 276): real writers' lines for the handwriting system test, from BRUSH (Brown University Stylus Handwriting, by
Kotani, Tellex and Tompkin, "Generating Handwriting via Decoupled Style Descriptors", ECCV 2020; for research only, not for
commercial use). The test downloads the lines it needs each time it runs, into a folder outside the repository; they are never
put into the repository, a package or an add-on.

The files are NumPy arrays saved with Python's pickle. They are read here by a restricted reader that knows only NumPy's array,
dtype and number types and builds plain lists from them: no code from a file is run, and NumPy is not needed.

    tools/brush-lines.py describe <file.npy>                   the structure of one file (what each part holds)
    tools/brush-lines.py fetch <out.json> [writers] [lines]     downloads the lines of some writers, writes them as JSON
                                                                (default: every writer of the mirror, every line)

What a line holds (as the authors' loader reads it): part 0 the line's points (x, y, and 1 where a new stroke begins), part 3 a 1
at the last point of each character, part 4 each point's character as a number; the numbers index the authors' list of
characters, read from their public configuration file at each run (only that one literal is taken from it, by Python's
literal reader; nothing of it is run). The JSON has per writer a list of {"text": ..., "strokes": [[[x, y], ...], ...]}.
"""
import ast
import re
import io
import json
import os
import pickle
import struct
import sys
import time
import urllib.request

# a public mirror of part of the data set (12 writers, about 165 lines each), as its authors' own download is not offered now
MIRROR = "https://huggingface.co/spaces/brayden-gg/decoupled-style-descriptors"
LISTING = "https://huggingface.co/api/spaces/brayden-gg/decoupled-style-descriptors/tree/main/data/writers"


class DType:
    def __init__(self, name, *_):
        self.name = name
        self.order = "<"

    def __setstate__(self, state):
        # (version, byte order, subarray, names, fields, elsize, alignment, flags)
        if isinstance(state, tuple) and len(state) > 1 and state[1] in ("<", ">", "|", "="):
            self.order = "<" if state[1] in ("|", "=") else state[1]

    def decode(self, raw):
        kind, size = self.name[0], int(self.name[1:] or 0)
        if kind == "f":
            fmt = {2: "e", 4: "f", 8: "d"}[size]
        elif kind == "i":
            fmt = {1: "b", 2: "h", 4: "i", 8: "q"}[size]
        elif kind == "u":
            fmt = {1: "B", 2: "H", 4: "I", 8: "Q"}[size]
        elif kind == "b":
            fmt = "?"
        elif kind == "U":
            n = size
            out = []
            for i in range(0, len(raw), 4 * n):
                out.append(raw[i:i + 4 * n].decode("utf-32-le" if self.order == "<" else "utf-32-be").rstrip("\0"))
            return out
        else:
            raise ValueError("dtype " + self.name)
        count = len(raw) // struct.calcsize(fmt)
        return list(struct.unpack(self.order + fmt * count, raw))


class Array:
    def __init__(self):
        self.shape = ()
        self.values = []

    def __setstate__(self, state):
        _, shape, dtype, fortran, data = state[:5]
        self.shape = tuple(shape)
        flat = list(data) if isinstance(data, list) else dtype.decode(data)
        if fortran and len(self.shape) > 1:
            raise ValueError("Fortran order")
        self.values = flat

    def plain(self):
        def nest(flat, shape):
            if not shape:
                return plain(flat[0]) if flat else None
            if len(shape) == 1:
                return [plain(v) for v in flat]
            step = 1
            for s in shape[1:]:
                step *= s
            return [nest(flat[i * step:(i + 1) * step], shape[1:]) for i in range(shape[0])]
        return nest(self.values, self.shape)


def reconstruct(_cls, _shape, _code):
    return Array()


def scalar(dtype, raw=b""):
    values = dtype.decode(raw)
    return values[0] if values else None


def plain(v):
    if isinstance(v, Array):
        return v.plain()
    if isinstance(v, (list, tuple)):
        return [plain(x) for x in v]
    return v


class Restricted(pickle.Unpickler):
    ALLOWED = {
        ("numpy.core.multiarray", "_reconstruct"): reconstruct,
        ("numpy._core.multiarray", "_reconstruct"): reconstruct,
        ("numpy", "ndarray"): Array,
        ("numpy", "dtype"): DType,
        ("numpy.core.multiarray", "scalar"): scalar,
        ("numpy._core.multiarray", "scalar"): scalar,
    }

    def find_class(self, module, name):
        try:
            return self.ALLOWED[(module, name)]
        except KeyError:
            raise pickle.UnpicklingError("not allowed in a data file: %s.%s" % (module, name))


def load(data):
    if not data.startswith(b"\x93NUMPY"):
        raise ValueError("not a .npy file")
    major = data[6]
    hlen = struct.unpack("<H", data[8:10])[0] if major == 1 else struct.unpack("<I", data[8:12])[0]
    start = (10 if major == 1 else 12) + hlen
    header = data[start - hlen:start].decode("latin-1")
    if "'|O'" not in header:
        raise ValueError("not an object array: " + header)
    top = Restricted(io.BytesIO(data[start:])).load()
    return plain(top)


def describe(v, depth=0, limit=3):
    pad = "  " * depth
    if isinstance(v, list):
        kinds = sorted({type(x).__name__ for x in v})
        print("%slist of %d (%s)" % (pad, len(v), ",".join(kinds)))
        if depth < 4:
            for x in v[:limit]:
                describe(x, depth + 1, limit)
    else:
        print("%s%r" % (pad, v))


CONFIG = MIRROR + "/resolve/main/config/GlobalVariables.py"


def characters():
    text = get(CONFIG).decode("utf-8")
    for line in text.splitlines():
        m = re.match(r"\s*CHARACTERS\s*=\s*(.+?)\s*$", line)
        if m:
            value = ast.literal_eval(m.group(1))
            if isinstance(value, str) and len(value) > 20:
                return value
    raise ValueError("no list of characters in " + CONFIG)


def line_of(top, chars):
    points, ends, codes = top[0], top[3], top[4]
    text = "".join(chars[codes[i]] for i in range(len(points)) if ends[i] == 1 and 0 <= codes[i] < len(chars))
    strokes = []
    for x, y, start in points:
        if start == 1 or not strokes:
            strokes.append([])
        strokes[-1].append([round(x, 2), round(y, 2)])
    return {"text": text.strip(), "strokes": [s for s in strokes if s]}


def get(url, tries=4):
    for i in range(tries):
        try:
            with urllib.request.urlopen(url, timeout=120) as r:
                return r.read()
        except Exception:  # (a busy mirror: once more after a pause)
            if i == tries - 1:
                raise
            time.sleep(5 * (i + 1))


def main(argv):
    if len(argv) >= 3 and argv[1] == "describe":
        with open(argv[2], "rb") as f:
            top = load(f.read())
        for i, part in enumerate(top):
            print("part %d:" % i)
            describe(part, 1)
        return 0
    if len(argv) >= 3 and argv[1] == "fetch":
        out = argv[2]
        want_writers = int(argv[3]) if len(argv) > 3 else 0
        want_lines = int(argv[4]) if len(argv) > 4 else 0
        writers = sorted(x["path"].rsplit("/", 1)[1] for x in json.loads(get(LISTING)) if x["type"] == "directory")
        if want_writers:
            writers = writers[:want_writers]
        chars = characters()
        result = {"source": "BRUSH (Kotani, Tellex, Tompkin; ECCV 2020; research use only) through " + MIRROR, "writers": {}}
        for w in writers:
            files = [x["path"] for x in json.loads(get(LISTING + "/" + w)) if x["type"] == "file" and x["path"].endswith(".npy")]
            files.sort(key=lambda p: int(p.rsplit("/", 1)[1][:-4]) if p.rsplit("/", 1)[1][:-4].isdigit() else 0)
            if want_lines:
                files = files[:want_lines]
            lines = []
            for p in files:
                line = line_of(load(get(MIRROR + "/resolve/main/" + p)), chars)
                if line["text"] and line["strokes"]:
                    lines.append(line)
            result["writers"][w] = lines
            print("writer %s: %d lines" % (w, len(lines)), flush=True)
        tmp = out + ".part"
        with open(tmp, "w") as f:
            json.dump(result, f)
        os.replace(tmp, out)
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
