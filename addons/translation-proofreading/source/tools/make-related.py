#!/usr/bin/env python3
"""Writes resources/en-related.tsv: related words of English words (1.7: "Related words" under a single word): the
related forms (derivationally related words: "decide" and "decision"), the broader words (hypernyms: "dog" and
"canine") and the narrower words (hyponyms: "dog" and "puppy"), from Princeton WordNet 3.0 (the same source and
license as the thesaurus: resources/en-thesaurus-LICENSE.txt).

    python3 tools/make-related.py [WordNet folder]     (default: /usr/share/wordnet, Ubuntu package wordnet-base)

Lines:   word<TAB>n:f=form;form,b=broad;broad,h=narrow;narrow|v:...      (n noun, v verb, a adjective, r adverb)
The senses are taken in WordNet's order (the most frequent first); a kind with no word is left out.
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
POS = [("noun", "n"), ("verb", "v"), ("adj", "a"), ("adv", "r")]
SENSES = 3     # senses of a word that count
PER_KIND = {"f": 5, "b": 5, "h": 8}
PER_SYNSET = {"b": 2, "h": 3}


def clean(w):
    w = w.replace("_", " ")
    if w.endswith(")") and "(" in w:
        w = w[: w.rindex("(")]
    return w


def read_data(path):
    out = {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("  "):
                continue
            head = line.split(" | ", 1)[0].split()
            offset, cnt = head[0], int(head[3], 16)
            words = [clean(head[4 + 2 * i]) for i in range(cnt)]
            i = 4 + 2 * cnt
            pcnt = int(head[i])
            ptrs = []
            for p in range(pcnt):
                sym, off, pos, st = head[i + 1 + 4 * p: i + 5 + 4 * p]
                ptrs.append((sym, off, pos, st))
            out[offset] = (words, ptrs)
    return out


def main():
    wn = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/wordnet"
    data = {}
    for name, tag in POS:
        data[tag] = read_data(os.path.join(wn, f"data.{name}"))
    table = {}
    for name, tag in POS:
        with open(os.path.join(wn, f"index.{name}"), encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("  "):
                    continue
                parts = line.split()
                lemma = clean(parts[0])
                if not lemma.isascii() or not lemma.replace("-", "").replace("'", "").isalpha() or lemma != lemma.lower():
                    continue   # words with spaces, capitals (names) and digits are not looked up one by one
                synsets = parts[-int(parts[2]):][:SENSES]
                kinds = {"f": [], "b": [], "h": []}
                for off in synsets:
                    words, ptrs = data[tag].get(off, ([], []))
                    for sym, toff, tpos, st in ptrs:
                        tdata = data.get({"n": "n", "v": "v", "a": "a", "s": "a", "r": "r"}[tpos], {})
                        twords = tdata.get(toff, ([], []))[0]
                        if sym in ("@", "@i"):
                            kinds["b"] += [w for w in twords[:PER_SYNSET["b"]]]
                        elif sym in ("~", "~i"):
                            kinds["h"] += [w for w in twords[:PER_SYNSET["h"]]]
                        elif sym == "+":
                            src, tgt = int(st[:2], 16), int(st[2:], 16)
                            if src and tgt and src <= len(words) and clean(words[src - 1]).lower() == lemma.lower() and tgt <= len(twords):
                                kinds["f"].append(twords[tgt - 1])
                bits = []
                for k in ("f", "b", "h"):
                    seen = []
                    for w in kinds[k]:
                        if w.lower() != lemma.lower() and w not in seen:
                            seen.append(w)
                    if seen:
                        bits.append(k + "=" + ";".join(seen[:PER_KIND[k]]))
                if bits:
                    table.setdefault(lemma, []).append(f"{tag}:" + ",".join(bits))
    out = os.path.join(ROOT, "resources", "en-related.tsv")
    with open(out, "w", encoding="utf-8") as f:
        f.write("# Related words, from Princeton WordNet 3.0 (resources/en-thesaurus-LICENSE.txt); made by tools/make-related.py\n")
        for lemma in sorted(table):
            f.write(lemma + "\t" + "|".join(table[lemma]) + "\n")
    print(f"{out}: {len(table)} words, {os.path.getsize(out)} bytes")


if __name__ == "__main__":
    main()
