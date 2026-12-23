#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""The start page through the real program (AP-5.4): every tile leads to its goal in two clicks at
most, with the mouse and with the keys; the gallery, the files opened last and the combinations.

Usage: e2e_start.py <fission359> <picture folder> <repository root> [runner...]

Every target of resources/start/tiles.json needs an entry in GOALS: a way nobody goes is a way
nobody knows to work.
"""

import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

APP, PICTURES = sys.argv[1:3]
ROOT = Path(sys.argv[3])
RUNNER = sys.argv[4:]
failures = []

# What there is once the goal is reached.
GOALS = {
    "kit:nameSign": "expectundo:startKit;expecttext:kitName,Namens- und Türschild",
    "kit:vases": "expectundo:startKit",
    "kit:cards": "expectundo:startKit",
    "kit:figures": "expectundo:startKit",
    "generator:vase": "recipe:vase",
    "generator:bauble": "recipe:bauble,place,place",
    "generator:snowflake": "recipe:snowflake",
    "generator:starGenerator": "recipe:starGenerator",
    "generator:boxWithLid": "recipe:boxWithLid,place,place",
    "mission:christmas-star": "expectmission:christmas-star,1",
    "mission:wall-bracket": "expectmission:wall-bracket,1",
    "mission:box-with-lid": "expectmission:box-with-lid,1",
    "mission:cookie-cutter": "expectmission:cookie-cutter,1",
    "part:wallHook": "expectundo:insertPart",
    "part:screwHoles": "expectundo:insertPart",
    "do:cutterFromPicture": "recipe:",
    # The tool is put away by its button: Esc is a shortcut, and those need an active window.
    "do:cutterFromDrawing": "expectsketch:active;menu:sketchtool.rectangle;sketchclickmm:-20,-15;sketchclickmm:20,15;"
                            "wait:1500;menu:sketchtool.;sketchclickmm:0,0;wait:1500;expectsketch:idle;"
                            "recipe:sketch,cookieCutter",
    "do:measureAndDraw": "expectsketch:active;clickitem:measureTipsClose",
    "do:empty": "recipe:;expectmodified:0",
}


def run(name, actions, data=None, theme="light", language="de", size="1280x800"):
    folder = tempfile.TemporaryDirectory()
    env = dict(os.environ, FISSION_DATA_DIR=data or folder.name, FISSION_PARK_WINDOW="1", FISSION_START_PAGE="1")
    command = RUNNER + [APP, "--smoke-test", os.path.join(PICTURES, "window-start-%s.png" % name),
                        "--language", language, "--size", size, "--theme", theme, "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=300)
    output = result.stdout + result.stderr
    lines = [line for line in output.splitlines()
             if ".qml" in line and ("Start" in line or "MeasureTips" in line) or "Binding loop" in line]
    folder.cleanup()
    if result.returncode != 0 or lines:
        failures.append(name)
        print("FAILED: %s: exit code %s for %r\n%s\n%s" % (name, result.returncode, actions, "\n".join(lines),
              output[-1500:]))


kits = {path.stem for path in (ROOT / "resources/kits").glob("*.json")}


def there(target):
    """The target the program shows: a kit that is not there yet gives way to what stands in."""
    while target and target["type"] == "kit" and target["id"] not in kits:
        target = target.get("instead")
    return target


tiles = []
for tile in json.loads((ROOT / "resources/start/tiles.json").read_text(encoding="utf-8"))["tiles"]:
    targets = [target for target in map(there, tile["targets"]) if target]
    if targets:
        tiles.append((tile["id"], targets))

for tile, targets in tiles:
    for target in targets:
        goal = GOALS["%s:%s" % (target["type"], target["id"])]
        clicks = ["clickitem:startTile_" + tile]
        if len(targets) > 1:
            clicks.append("clickitem:startTarget_%s_%s" % (tile, target["id"]))
        assert len(clicks) <= 2
        run("%s-%s" % (tile, target["id"]), ";".join(clicks + [goal]))

# With the keys: the first tile has the focus; the arrows go on; Enter opens and goes there.
position = [tile for tile, _ in tiles].index("christmas")
assert position < 5
run("keys", "expectfocus:startTile_%s;" % tiles[0][0] + "key:Right;" * position + "expectfocus:startTile_christmas;"
    "key:Return;expectfocus:startTarget_christmas_bauble;key:Down;expectfocus:startTarget_christmas_snowflake;"
    "key:Return;recipe:snowflake;expectfocus:!startPage")
run("keys-escape", "key:Right;" * position + "key:Return;expectfocus:startTarget_christmas_bauble;key:Escape;"
    "expectfocus:startTile_christmas;key:Left;expectfocus:startTile_%s;key:Down;key:Up;expectfocus:startTile_%s"
    % (tiles[position - 1][0], tiles[position - 1][0]))
# On a Mac, Tab stops at buttons only when the person has turned that on in the system's settings.
if sys.platform != "darwin":
    run("keys-tab", "key:Right;" * (position - 1) + "key:Tab;expectfocus:startTile_christmas")

# "Made like this": a copy of its own that is not saved; a kit opens with the bar of its choices.
run("gallery-model", "clickitem:startExample_mandala-coaster;recipe:cylinder,tube,kaleidoscope,tube,combine;expectmodified:0")
run("gallery-kit", "clickitem:startExample_star-sign;expectundo:startKit;expecttext:kitName,Namens- und Türschild;wait:1500")

# How it looks: open tile, both themes, both languages, a small window.
run("light", "clickitem:startTile_christmas;wait:2500")
run("dark", "wait:3000", theme="dark", language="en")
run("small", "clickitem:startTile_holder;wait:2500", size="900x640")
run("large", "wait:3500", size="1600x2000")
run("tips", "clickitem:startTile_sparePart;expectsketch:active;wait:1200", theme="dark")

# Files that are gone or damaged, and combinations (one of a kit that is not there, one unreadable).
with tempfile.TemporaryDirectory() as data:
    examples = ROOT / "apps/fission359/resources/examples"
    fine, gone, damaged = (os.path.join(data, name + ".fission") for name in ("Fertig", "Verschoben", "Kaputt"))
    Path(fine).write_bytes((ROOT / "resources/inspiration/keychain/model.fission").read_bytes())
    Path(damaged).write_bytes((examples / "star.fission").read_bytes()[:900])
    Path(data, "recent.ini").write_text("[General]\nrecentFiles=%s, %s, %s\n" % (fine, gone, damaged), encoding="utf-8")
    os.makedirs(os.path.join(data, "combinations"))

    def combination(number, **values):
        Path(data, "combinations", "combination-%d.json" % number).write_text(json.dumps(
            dict({"format": 1, "id": "combination-%d" % number, "seed": "", "choices": {}}, **values)), encoding="utf-8")

    combination(1, name="Unser Türschild", kit="nameSign", choices={"shape": "hexagon", "colours": "mint"})
    combination(2, name="Von früher", kit="goneKit")
    Path(data, "combinations", "combination-3.json").write_text("{ cut off", encoding="utf-8")
    run("files", "wait:4000;expecttext:startUnreadable,combination-3.json;wait:500", data, size="1280x1100")
    run("combination", "clickitem:startCombination_0;expectundo:startKit;expecttext:kitName,Namens- und Türschild", data)
    run("recent", "clickitem:startForget_1;clickitem:startRecent_0;recipe:box,cylinder,combine,text;expectmodified:0", data)
    kept = Path(data, "recent.ini").read_text(encoding="utf-8")
    if "Verschoben" in kept or "Fertig" not in kept:
        failures.append("forget")
        print("FAILED: the list of recent files is now\n" + kept)

if failures:
    sys.exit("FAILED: " + ", ".join(failures))
print("OK")
