#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the start page (AP-5.4), without building the program.

resources/start/tiles.json: every tile and every target has its words in German and in English, and
leads to something that is there: a kit, a generator, a mission, a building block, or a way the
interface knows ("do"). A kit may be missing (it comes later: the tile or the target then does not
show), but then its name has to be one of those that are planned. resources/inspiration/: every
example has its words, one file and a picture, and all pictures together stay below 3 MB.

Usage: check_start.py [repository root]
"""

import json
import re
import sys
from pathlib import Path

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
PLANNED_KITS = {"cards", "vases", "figures"}
MOST_PICTURES = 3 * 1024 * 1024
problems = []


def names(folder, ending):
    return {path.stem for path in (root / folder).glob("*" + ending)}


main = (root / "apps/fission359/qml/Main.qml").read_text(encoding="utf-8")
controller = (root / "src/ui/src/start_controller.cpp").read_text(encoding="utf-8")
listed = re.search(r"StartController::actions\(\) \{(.*?)\n\}", controller, re.S).group(1)
actions = set(re.findall(r'"(\w+)"', listed))
generators = set(re.findall(r'type: "(\w+)"', (root / "apps/fission359/qml/GeneratorCatalog.qml").read_text(encoding="utf-8")))
icons = (root / "apps/fission359/qml/icons.js").read_text(encoding="utf-8")
there = {
    "kit": names("resources/kits", ".json") - {"schema"},
    "generator": generators,
    "mission": names("apps/fission359/resources/missions", ".json"),
    "part": names("resources/parts", ".fissionpart"),
    "do": actions,
}
for action in actions - {"empty"}:
    if 'case "%s"' % action not in main:
        problems.append("Main.qml has no way for the action %s" % action)


def read(path):
    try:
        content = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        problems.append("%s: %s" % (path.relative_to(root), error))
        return {}
    if content.get("format") != 1:
        problems.append("%s: the format must be 1" % path.relative_to(root))
    return content


def check_words(where, entry, longest=44):
    for key, most in (("name", 34), ("text", longest)):
        for language in ("de", "en"):
            words = (entry.get(key) or {}).get(language, "")
            if not words.strip():
                problems.append("%s: no %s in %s" % (where, key, language))
            elif len(words) > most:
                problems.append("%s: %s in %s is longer than %d characters" % (where, key, language, most))


def check_target(where, target):
    """Whether the target, or what stands in for it, is there."""
    check_words(where, target, 30)  # one line
    kind, wanted = target.get("type"), target.get("id")
    found = wanted in there.get(kind, ())
    if not found and not (kind == "kit" and wanted in PLANNED_KITS):
        problems.append("%s: there is no %s %s" % (where, kind, wanted))
    if "instead" in target:
        found = check_target(where + " (instead)", target["instead"]) or found
    return found


examples = read(root / "resources/inspiration/index.json").get("examples", [])
ids = [example.get("id") for example in examples]
tiles = read(root / "resources/start/tiles.json").get("tiles", [])
shown = 0
for tile in tiles:
    where = "tiles.json: %s" % tile.get("id")
    check_words(where, tile)
    picture = tile.get("picture", "")
    if picture.startswith("icon:"):
        if not re.search(r"\b%s\b" % re.escape(picture[5:]), icons):
            problems.append("%s: there is no icon %s" % (where, picture[5:]))
    elif picture not in ids:
        problems.append("%s: there is no example %s for its picture" % (where, picture))
    if not tile.get("targets"):
        problems.append("%s: leads nowhere" % where)
    shown += any([check_target("%s: %s" % (where, target.get("id")), target) for target in tile.get("targets", [])])
if len({tile.get("id") for tile in tiles}) != len(tiles):
    problems.append("tiles.json: two tiles have the same id")

folder = root / "resources/inspiration"
if len(ids) < 20 or len(set(ids)) != len(ids):
    problems.append("inspiration/index.json: 20 examples or more, each with an id of its own")
if {path.name for path in folder.iterdir() if path.is_dir()} != set(ids):
    problems.append("inspiration: the folders and index.json do not name the same examples")
size = 0
for example in examples:
    where = "inspiration/%s" % example.get("id")
    check_words(where, example)
    files = [name for name in ("model.fission", "combination.json") if (folder / example["id"] / name).is_file()]
    if len(files) != 1:
        problems.append("%s: needs either model.fission or combination.json" % where)
    picture = folder / example["id"] / "preview.png"
    if not picture.is_file():
        problems.append("%s: has no preview.png (scripts/tools/make_gallery_pictures.py)" % where)
    else:
        size += picture.stat().st_size
if size > MOST_PICTURES:
    problems.append("inspiration: the pictures take %d kB, more than %d" % (size // 1024, MOST_PICTURES // 1024))

if problems:
    print("\n".join(problems))
    sys.exit(1)
print("OK: %d tiles (%d shown now) and %d examples (pictures: %d kB)." % (len(tiles), shown, len(ids), size // 1024))
