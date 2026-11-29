#!/usr/bin/env python3
"""Repairs the free songs' lyrics in songs/free/songs.json, in place.

Some WorshipCommons songs have only their first verse laid out line by line:
later verses run on in long lines broken at random ("We should never be /
discouraged; take it to the Lord in prayer. Can we / find a friend..."), and
some carry the chorus inside each verse. On slides that overflows and mixes
verse and chorus. This script:

- lays such a section out again in lines like the song's well-formed verse,
  breaking at punctuation (a slide is two lines);
- takes a chorus written out inside a verse out of it, and plays the chorus
  after that verse instead.

Each changed song keeps its original text as "was", so Lumen can update a
library's copy only while it is still the original (never a song the church
has edited), and so running this again starts from the original.

    python3 -I tools/songs/clean_free_songs.py songs/free/songs.json

Raise "version" in the file afterwards so libraries pick up the change.
"""

import difflib
import json
import re
import sys

HEADER = re.compile(r"^(Verse|Chorus|Pre-Chorus|Bridge|Tag|Ending|Outro|Coda|Intro|Interlude)(\s+\d+)?$")
CHORD = re.compile(r"\[[^\]]*\]")
PUNCT = (",", ";", ":", ".", "!", "?", "—", "–", ")")


def plain(text):
    return CHORD.sub("", text)


def norm_words(tokens):
    return [re.sub(r"[^\w']", "", plain(t)).lower() for t in tokens if re.sub(r"[^\w']", "", plain(t))]


def parse(body):
    """[(label or None, [lines])] in order; a header alone is (label, [])."""
    sections, current = [], None
    for raw in body.split("\n"):
        line = raw.strip()
        if not line:
            if current is not None:
                sections.append(current)
                current = None
            continue
        if HEADER.match(line):
            if current is not None:
                sections.append(current)
            current = (line, [])
            continue
        if current is None:
            current = (None, [])
        current[1].append(line)
    if current is not None:
        sections.append(current)
    return sections


INTERNAL = re.compile(r"[.!?;] +[\"'“‘(]?[A-Z]")


def mid_breaks(lines):
    """Lines that stop mid-sentence: no punctuation, the next starts in lower case."""
    return sum(1 for a, b in zip(lines, lines[1:])
               if not plain(a).rstrip().endswith(PUNCT) and plain(b).lstrip()[:1].islower())


def is_broken(lines, ref):
    """Run-on lines, or lines broken mid-sentence, where the song's
    well-formed section has neither."""
    if not lines:
        return False
    ref_max = max(len(plain(l)) for l in ref) if ref else 55
    if max(len(plain(l)) for l in lines) > max(62, ref_max * 1.35):
        return True
    ref_internal = ref is not None and any(INTERNAL.search(plain(l)) for l in ref)
    if not ref_internal and any(INTERNAL.search(plain(l)) for l in lines):
        return True
    ref_mid = mid_breaks(ref) if ref else 0
    return ref_mid == 0 and mid_breaks(lines) > 0


def reflow(lines, width):
    """Lines about width characters long, broken at punctuation and capitals."""
    tokens = " ".join(lines).split()
    ends, pos = [], 0
    for t in tokens:
        pos += len(plain(t)) + 1
        ends.append(pos)
    total = ends[-1]
    n = max(1, round(total / width))
    if n == 1:
        return [" ".join(tokens)]
    breaks, last = [], 0
    for i in range(1, n):
        ideal = i * total / n
        best, best_score = None, None
        for j in range(last + 1, len(tokens)):
            # Break before token j (after token j-1).
            off = abs(ends[j - 1] - ideal) / width
            if off > 0.4:
                if ends[j - 1] > ideal:
                    break
                continue
            score = off * 4
            prev = plain(tokens[j - 1])
            if prev.endswith((";", ":", ".", "!", "?", "—", "–")):
                score -= 3.5
            elif prev.endswith(PUNCT):
                score -= 2.5
            if plain(tokens[j])[:1].isupper():
                score -= 0.75
            if best_score is None or score < best_score:
                best, best_score = j, score
        if best is not None:
            breaks.append(best)
            last = best
    out, start = [], 0
    for b in breaks + [len(tokens)]:
        out.append(" ".join(tokens[start:b]))
        start = b
    return [l for l in out if l]


def strip_chorus(lines, chorus_lines):
    """The verse without a chorus written out at its end, or None."""
    tokens = " ".join(lines).split()
    chorus = norm_words(" ".join(chorus_lines).split())
    if len(chorus) < 6:
        return None
    words = []  # (normalised word, token index)
    for i, t in enumerate(tokens):
        w = re.sub(r"[^\w']", "", plain(t)).lower()
        if w:
            words.append((w, i))
    head = chorus[:4]
    for k in range(1, len(words) - 3):
        if [w for w, _ in words[k:k + 4]] != head:
            continue
        rest = [w for w, _ in words[k:]]
        if len(rest) < 0.6 * len(chorus) or len(rest) > 1.3 * len(chorus):
            continue
        if difflib.SequenceMatcher(None, rest, chorus[:len(rest)]).ratio() >= 0.8:
            kept = tokens[:words[k][1]]
            return [" ".join(kept)] if kept else []
    return None


def clean(body):
    sections = parse(body)
    labelled = [s for s in sections if s[0]]
    if not labelled:
        return body
    # The layout to follow: the first section whose lines read well.
    ref = None
    for label, lines in sections:
        if len(lines) >= 2 and max(len(plain(l)) for l in lines) <= 62 and mid_breaks(lines) == 0:
            ref = lines
            break
    width = (sum(len(plain(l)) + 1 for l in ref) / len(ref)) if ref else 42
    chorus = next((lines for label, lines in sections if label and label.startswith("Chorus") and lines), None)

    out, changed = [], False
    for label, lines in sections:
        repeat = False
        if chorus is not None and label and label.startswith("Verse") and lines:
            stripped = strip_chorus(lines, chorus)
            if stripped is not None:
                lines, repeat, changed = stripped, True, True
        if lines and lines is not ref and is_broken(lines, ref):
            lines, changed = reflow(lines, width), True
        if label or lines:
            out.append("\n".join(([label] if label else []) + lines))
        if repeat:
            out.append(next(l for l, ls in sections if l and l.startswith("Chorus") and ls))
    return "\n\n".join(out) if changed else body


def main(path):
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    changed = 0
    for song in data["songs"]:
        if song.get("format") != "text":
            continue
        original = song.get("was", song["body"])
        cleaned = clean(original)
        if cleaned != original:
            song["body"], song["was"] = cleaned, original
            changed += 1
        else:
            song["body"] = original
            song.pop("was", None)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, separators=(",", ":"))
        f.write("\n")
    print(f"{changed} songs repaired")


if __name__ == "__main__":
    main(sys.argv[1])
