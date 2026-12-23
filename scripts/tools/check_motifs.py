#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the motifs of the library (AP-5.9), without building the program.

Every resources/motifs/<category>/<id>.svg must say who made it, where it comes from and under
which license; it needs names and keywords in German and English, a smallest width, and layers of
plain filled outlines. Tiles of patterns must reach the edges of their tile. index.json must be up
to date. Whether a motif can be printed is checked by the unit tests.

Usage: check_motifs.py [repository root]
"""

import re
import sys
import xml.etree.ElementTree as xml
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from motifs import reader  # noqa: E402

CATEGORIES = {"christmas", "winter", "easter", "birthday", "love", "nature", "animals", "sky", "ornaments", "symbols",
              "patterns"}
LICENSES = {"CC0-1.0", "CC-BY-4.0"}
LEAST, LEAST_WINTER, LEAST_WORDS = 150, 50, 3
NAME = re.compile(r"[a-z0-9]+(-[a-z0-9]+)*")
COLOUR = re.compile(r"#[0-9a-f]{6}")
PATH = re.compile(r"(M-?[\d.]+ -?[\d.]+([LC](-?[\d.]+ ?)+)+Z)+")


def outline_problems(root):
    """Only layers with one filled path each: nothing an importer could understand differently."""
    for part in root:
        kind = part.tag.replace(reader.SVG, "")
        if kind in ("title", "metadata"):
            continue
        if kind != "g" or set(part.attrib) != {"id", "fill"}:
            yield "only <g id fill> may stand beside title and metadata, not <%s>" % kind
            continue
        if not COLOUR.fullmatch(part.get("fill")):
            yield "layer %s: the colour must be #rrggbb" % part.get("id")
        if len(part) != 1 or part[0].tag != reader.SVG + "path" or set(part[0].attrib) != {"d"}:
            yield "layer %s: must hold one <path d>" % part.get("id")
        elif not PATH.fullmatch(part[0].get("d")):
            yield "layer %s: the path must be made of M, L, C and Z, every outline closed" % part.get("id")


def tile_problems(root, wide, high):
    """What touches one edge of a tile must go on at the opposite one: the same places on both."""
    for g in root.findall(reader.SVG + "g"):
        places = {"left": set(), "right": set(), "bottom": set(), "top": set()}
        for loop in g[0].get("d").split("Z"):
            numbers = [float(n) for n in re.findall(r"-?[\d.]+", loop)]
            for x, y in zip(numbers[::2], numbers[1::2]):
                for side, on, along, end in (("left", abs(x) < 2e-3, y, high), ("right", abs(x - wide) < 2e-3, y, high),
                                             ("top", abs(y) < 2e-3, x, wide), ("bottom", abs(y - high) < 2e-3, x, wide)):
                    if on and 0.02 < along < end - 0.02:
                        places[side].add(along)
        for one, other in (("left", "right"), ("right", "left"), ("top", "bottom"), ("bottom", "top")):
            for along in places[one]:
                if all(abs(along - v) > 0.05 for v in places[other]):
                    yield "layer %s: at %.2f on the %s edge nothing goes on at the %s one" % (g.get("id"), along, one, other)


def problems_of(file):
    entry, root = reader.entry(file), xml.parse(file).getroot()
    if not NAME.fullmatch(entry["id"] or "") or entry["id"] != file.stem:
        yield "the id must be the file name, in small letters: %s" % entry["id"]
    if entry["category"] not in CATEGORIES or entry["category"] != file.parent.name:
        yield "unknown category, or not the folder: %s" % entry["category"]
    if entry["license"] not in LICENSES:
        yield "license %s; allowed: %s" % (entry["license"], ", ".join(sorted(LICENSES)))
    elif "SPDX-License-Identifier: %s" % entry["license"] not in file.read_text(encoding="utf-8"):
        yield "the SPDX comment does not name the license"
    for key in ("author", "source"):
        if not (entry[key] or "").strip():
            yield "no %s" % key
    for language in ("de", "en"):
        if not (entry["name"][language] or "").strip():
            yield "no name (%s)" % language
        words = [w.lower() for w in entry["keywords"][language]]
        if len(set(words)) < LEAST_WORDS or len(set(words)) < len(words):
            yield "needs %d different keywords (%s)" % (LEAST_WORDS, language)
    if not 5 <= entry["minWidth"] <= entry["width"]:
        yield "the smallest width must be a number up to the recommended width"
    drawn = [g.get("id") for g in root.findall(reader.SVG + "g")]
    if not drawn or [one["id"] for one in entry["layers"]] != drawn or len(set(drawn)) < len(drawn):
        yield "the layers in the metadata are not those in the drawing"
    for one in entry["layers"]:
        if not NAME.fullmatch(one["id"] or "") or not one["de"] or not one["en"]:
            yield "layer %s needs an id and two names" % one["id"]
    found = list(outline_problems(root))
    yield from found
    if entry["category"] == "patterns" and not found:
        yield from tile_problems(root, entry["width"], entry["height"])


def main():
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
    folder, problems, seen, counts = root / "resources/motifs", [], {}, {}
    files = sorted(folder.rglob("*.svg"))
    for file in files:
        name = file.relative_to(folder)
        try:
            problems += ["%s: %s" % (name, p) for p in problems_of(file)]
        except (ValueError, TypeError, xml.ParseError) as mistake:
            problems.append("%s: cannot be read: %s" % (name, mistake))
        if file.stem in seen:
            problems.append("%s: the id is taken by %s" % (name, seen[file.stem]))
        seen[file.stem] = name
        counts[file.parent.name] = counts.get(file.parent.name, 0) + 1
    winter = counts.get("christmas", 0) + counts.get("winter", 0)
    if len(files) < LEAST or winter < LEAST_WINTER or CATEGORIES - set(counts):
        problems.append("%d motifs, %d of them Christmas and winter; needed: %d, %d, and one in every category" % (
            len(files), winter, LEAST, LEAST_WINTER))
    if not problems:
        index = folder / "index.json"
        if not index.exists() or index.read_text(encoding="utf-8") != reader.index_text(folder):
            problems.append("index.json is not up to date: run scripts/tools/make_motifs.py --index")
    for problem in problems:
        print(problem)
    if not problems:
        print("OK: %d motifs, %d of them Christmas and winter, are complete." % (len(files), winter))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
