#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plays every mission through the real program (AP-5.1), step by step, and each with a wrong way.

Usage: e2e_missions.py <fission359> <picture folder> <missions folder> <test missions> [runner...]

Every mission file needs a way here: a mission nobody plays is a mission nobody knows to work.
"""

import json
import math
import os
import struct
import subprocess
import sys
import tempfile
import time
import zlib

APP, PICTURES, MISSIONS, TEST_MISSIONS = sys.argv[1:5]
RUNNER = sys.argv[5:]
failures = []


def run(picture, actions, *extra, language="de", size="1280x800", environment=None):
    folder = tempfile.TemporaryDirectory()  # settings and rescued work of its own
    env = dict(os.environ, FISSION_DATA_DIR=folder.name, FISSION_PARK_WINDOW="1", **(environment or {}))
    command = RUNNER + [APP, *extra, "--smoke-test", os.path.join(PICTURES, "window-mission-%s.png" % picture),
                        "--language", language, "--size", size, "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=400)
    output = result.stdout + result.stderr
    lines = [line for line in output.splitlines() if "Mission" in line and ".qml" in line or "Binding loop" in line]
    folder.cleanup()
    if result.returncode != 0 or lines:
        failures.append(picture)
        print("FAILED: %s: exit code %s for %r\n%s\n%s" % (picture, result.returncode, actions, "\n".join(lines),
              "\n".join(line for line in output.splitlines() if "warning" in line or "error" in line)))


def drawing(path, filled=False):
    """A heart, drawn as a line about 4 mm wide or filled with a felt pen (a grey PNG, 320 x 320)."""
    size, reach = 320, 6.0  # pixels; the reach is half the width of the pen
    edge = [(160 + 7.5 * 16 * math.sin(t) ** 3,
             150 - 7.5 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)))
            for t in (2 * math.pi * k / 1500 for k in range(1500))]
    ink = [[0.0] * size for _ in range(size)]  # 1 = ink, soft at the edge as in a photo
    for x, y in edge:
        for row in range(int(y - 8), int(y + 9)):
            for column in range(int(x - 8), int(x + 9)):
                cover = min(1.0, max(0.0, reach + 0.5 - math.hypot(column - x, row - y)))
                ink[row][column] = max(ink[row][column], cover)
    if filled:
        for row in range(size):
            crossings = sorted(p[0] + (row - p[1]) * (q[0] - p[0]) / (q[1] - p[1])
                               for p, q in zip(edge, edge[1:] + edge[:1]) if (p[1] <= row) != (q[1] <= row))
            for left, right in zip(crossings[::2], crossings[1::2]):
                for column in range(math.ceil(left), math.floor(right) + 1):
                    ink[row][column] = 1.0
    rows = [bytes([0]) + bytes(250 - round(230 * value) for value in line) for line in ink]

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 0, 0, 0, 0))
                   + chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b""))


def steps(mission, *parts):
    """The actions of each step, with a check after it that the next one is asked for."""
    out = ["mission:" + mission, "expectmission:%s,1" % mission]
    for number, part in enumerate(parts, 2):
        out += [part, "expectmission:%s,%s" % (mission, "done" if number == len(parts) + 1 else number)]
    return ";".join(out)


CHECK = "menu:printcheck;wait:3000"

with tempfile.TemporaryDirectory() as data:
    def export(name):
        return "clickitem:printCheckClose;export:%s;wait:1500" % os.path.join(data, name + ".3mf")

    picture = os.path.join(data, "heart.png")
    drawing(picture)
    solid = os.path.join(data, "solid.png")
    drawing(solid, filled=True)

    ways = {
        "keychain": [
            "flyout:shapes;put:box", "type:50,tab,20,tab,4,enter", "menu:roundVertical;value:cornerRadius,4",
            "put:text;set:text,LENA;value:size,6;value:x,0;value:y,0;value:z,4",
            "puthole:cylinder;value:x,-18;value:y,0;value:z,-1;value:height,8",
            "value:radius,2.5;distance:left,5", "step:1;color:#e53935", CHECK, export("keychain")],
        "christmas-star": [
            "flyout:decorate;clickitem:generator_starGenerator", "value:outerDiameter,80",
            "put:sphere;value:radius,10;value:x,0;value:y,0;value:z,-4", "selectall;flyout:combine;clickitem:combine_melt",
            "value:softness,5", "puthole:cylinder;value:x,0;value:y,32;value:z,-1;value:radius,1;wait:3000",
            "step:0;value:points,6;wait:2000", "export:%s;wait:1500" % os.path.join(data, "star.3mf")],
        "wall-bracket": [
            "menu:sketch;click:60,60;expectsketch:active;menu:view.top;menu:view.zoomin;menu:view.zoomin;menu:view.zoomin;wait:1200;menu:sketchtool.line",
            "sketchclickmm:-30,20;sketchclickmm:30,20;sketchclickmm:30,15;sketchclickmm:-25,15;sketchclickmm:-25,-20;"
            "sketchclickmm:-30,-20;sketchclickmm:-30,20;menu:sketchtool.;sketchclickmm:-27,-10;clickitem:sketchPull;value:distance,30",
            "menu:view.home;wait:800;menu:selectnone;clickmm:-25,15,20;menu:round;value:radius,6",
            "menu:selectnone;clickmm:-25,-10,15;menu:drillHole;clickitem:drillSizeM4;clickitem:drillKind_countersink",
            "value:u,8;wait:1500;menu:selectnone;clickmm:-25,-10,7;menu:drillHole;clickitem:drillSizeM4;"
            "clickitem:drillKind_countersink;value:u,-8", CHECK, "recipestep:1;value:distance,40;wait:1000",
            export("bracket")],
        "box-with-lid": [
            "flyout:decorate;clickitem:generator_boxWithLid", "value:width,70;value:depth,50;value:height,30",
            "clickitem:switch_sliding", "value:clearance,0.3",
            CHECK,
            "clickitem:printCheckClose;menu:selectnone;menu:view.top;wait:800;clickmm:75,0,3;menu:engraveText;value:size,60;"
            "expectguide:zu groß;set:text,Nudeln;value:size,8",
            "export:%s;wait:1500" % os.path.join(data, "box.3mf")],
        "cookie-cutter": [
            "import:%s;clickitem:segment_outline;clickitem:pictureCutter;wait:1500" % picture,
            "value:height,15", "clickitem:switch_sharpen", CHECK, export("cutter")],
    }
    files = sorted(name[:-5] for name in os.listdir(MISSIONS) if name.endswith(".json"))
    if files != sorted(ways):
        failures.append("the ways")
        print("FAILED: missions %s, but ways for %s" % (files, sorted(ways)))
    for mission, parts in ways.items():
        with open(os.path.join(MISSIONS, mission + ".json"), encoding="utf-8") as file:
            count = len(json.load(file)["steps"])
        if count != len(parts):
            failures.append(mission)
            print("FAILED: %s has %d steps, its way %d" % (mission, count, len(parts)))
            continue
        run(mission, steps(mission, *parts))

    # AP-4.5d: from the picture to a form that can be printed, against the clock.
    begun = time.monotonic()
    run("cutter-clock", "mission:cookie-cutter;import:%s;clickitem:segment_outline;clickitem:pictureCutter;recipe:sketch,cookieCutter;"
        "expectundo:cookieCutter;menu:printcheck;wait:1500;expecttext:printCheckSummary,Druckbereit;"
        "clickitem:printCheckClose;export:%s" % (picture, os.path.join(data, "clock.3mf")))
    if time.monotonic() - begun > 120:
        failures.append("cutter-clock")
        print("FAILED: from the picture to the form took %.0f s" % (time.monotonic() - begun))
    # The same in the dark, sharpened, and undone in one step.
    run("cutter-dark", "mission:cookie-cutter;import:%s;clickitem:segment_outline;clickitem:pictureCutter;recipe:sketch,cookieCutter;"
        "clickitem:switch_sharpen;menu:undo;menu:undo;recipe:;menu:redo;menu:redo;wait:1000" % solid, "--theme", "dark",
        language="en")

    # The wrong way: a gentle word, nothing is blocked, and the mission goes on from there.
    run("wrong-keychain",
        "mission:keychain;put:sphere;expectguide:andere Form;expectmission:keychain,1;menu:undo;expectguide:;put:box;"
        "expectmission:keychain,2;type:20,tab,50,tab,4,enter;expectguide:vertauscht;expectmission:keychain,2")
    run("wrong-star",
        "mission:christmas-star;put:star;expectguide:einfache Stern;expectmission:christmas-star,1", language="de")
    run("wrong-bracket",
        "mission:wall-bracket;put:box;expectguide:sketch;expectmission:wall-bracket,1", language="en")
    run("wrong-box",
        "mission:box-with-lid;flyout:decorate;clickitem:generator_boxWithLid;value:width,50;value:depth,70;"
        "expectguide:vertauscht;expectmission:box-with-lid,2")
    run("wrong-cutter",
        "mission:cookie-cutter;import:%s;clickitem:segment_relief;clickitem:pictureImport;wait:2500;expectguide:Relief;"
        "expectmission:cookie-cutter,1" % picture)

    # A filled drawing keeps its shape (it is no shadow). Pulling it is said to be wrong; the tile of
    # the generators opens the sketch, and the click into the shape makes the cutter.
    run("wrong-solid", "mission:cookie-cutter;import:%s;clickitem:segment_outline;clickitem:pictureImport;wait:1500;"
        "expectguide:erst die Zeichnung;"
        "rowdouble:0;wait:1500;expectsketchelements:spline=2;sketchclickmm:0,0;clickitem:sketchPull;value:distance,15;"
        "expectguide:massiv;expectmission:cookie-cutter,1;menu:undo;menu:undo;"
        "flyout:decorate;clickitem:generator_cookiecutter;expectsketch:active;wait:1500;sketchclickmm:0,0;wait:1500;"
        "expectsketch:idle;recipe:sketch,cookieCutter;expectmission:cookie-cutter,2" % solid)

    # Working ahead counts; what is taken away again is said, and the mission does not go back.
    run("ahead",
        "mission:keychain;put:box;value:width,50;value:depth,20;value:height,4;menu:roundVertical;value:cornerRadius,4;"
        "expectmission:keychain,4;selectall;menu:delete;expectguide:Quader als Schild;expectmission:keychain,4")

    # A mission is a file: one from a folder of its own stands in the overview and can be played.
    run("own-file", "mission:test-two-boxes;expectmission:test-two-boxes,1;put:box;expectmission:test-two-boxes,2;"
        "put:box;expectmission:test-two-boxes,done", environment={"FISSION_MISSIONS_DIR": TEST_MISSIONS})
    run("broken", "mission:test-broken;wait:3000;expecthint:hat einen Fehler",
        environment={"FISSION_MISSIONS_DIR": TEST_MISSIONS})

    # The overview, light and dark; the guide off and back; the first start leads into the first mission.
    for theme, language in (("light", "de"), ("dark", "en")):
        run("overview-" + theme, "menu:missions;wait:600", "--theme", theme, language=language)
        run("card-" + theme, "mission:keychain;put:box;expectmission:keychain,2", "--theme", theme,
            language=language)
    run("off", "clickitem:startClose;menu:missions;clickitem:missionStart_keychain;clickitem:missionGotIt;clickitem:missionPill;"
        "clickitem:missionOff;expectpref:missionGuide,false;put:box;expectmission:keychain,2;menu:guide;"
        "expecttext:missionTitle,Maße;search:lotse,menu.guide;search:tutorial,menu.missions",
        environment={"FISSION_START_PAGE": "1"})
    run("first-run", "clickitem:firstRunNext;clickitem:firstRunNext;clickitem:firstRunNext;"
        "clickitem:firstRunMission;expectmission:keychain,1;expectpref:firstRunDone,true",
        environment={"FISSION_FIRST_RUN": "1"})

if failures:
    print("FAILED:", ", ".join(failures))
    sys.exit(1)
print("OK")
