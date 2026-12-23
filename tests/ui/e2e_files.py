#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of the file features through the real program (AP-1.10).

Starts the program several times with a data folder of its own and checks what a person would:
save and open again, a crash (kill -9) and the rescue card, quitting a project that was never
saved, and the export files. Usage: e2e_files.py <fission359> [runner...]
"""

import json
import os
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

APP = sys.argv[1]
RUNNER = sys.argv[2:]  # e.g. xvfb-run ...; empty on macOS


def run(data, actions, *extra, expect_killed=False, first_run=False, start_page=False,
        expect_failure=False):
    """One start of the program: a picture of the window is taken after the actions."""
    picture = os.path.join(data, "picture.png")
    env = dict(os.environ, FISSION_DATA_DIR=data, FISSION_PARK_WINDOW="1")
    if first_run:
        env["FISSION_FIRST_RUN"] = "1"
    if start_page:
        env["FISSION_START_PAGE"] = "1"
    command = RUNNER + [APP, *extra, "--smoke-test", picture, "--language", "en",
                        "--size", "1280x800", "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=120)
    if expect_killed:
        # kill -9 shows as -9, or as 137 when a wrapper (xvfb-run) reports it for the program
        if result.returncode not in (-9, 137):
            fail("the program should have been killed (-9), exit code %s\n%s%s"
                 % (result.returncode, result.stdout, result.stderr))
    elif expect_failure:
        check(result.returncode != 0, "%r should have failed" % actions)
    elif result.returncode != 0:
        fail("exit code %s for %r\n%s%s" % (result.returncode, actions, result.stdout, result.stderr))
    return result


def fail(message):
    print("FAILED:", message)
    sys.exit(1)


def check(condition, message):
    if not condition:
        fail(message)


def pixels(png):
    """(width, height, [(r, g, b), ...]) of an 8 bit PNG without interlacing, as Qt writes it."""
    position, packed, header = 8, b"", None
    while position < len(png):
        length, kind = struct.unpack(">I4s", png[position:position + 8])
        content = png[position + 8:position + 8 + length]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", content)
        elif kind == b"IDAT":
            packed += content
        position += 12 + length
    width, height, depth, colour = header[:4]
    check(depth == 8 and colour in (2, 6) and header[6] == 0, "unexpected kind of PNG: %s" % (header,))
    step = 3 if colour == 2 else 4
    raw, row = zlib.decompress(packed), width * step
    before, found = bytearray(row), []
    for y in range(height):
        start = y * (row + 1)
        way, line = raw[start], bytearray(raw[start + 1:start + 1 + row])
        for x in range(row):
            left = line[x - step] if x >= step else 0
            up = before[x]
            corner = before[x - step] if x >= step else 0
            if way == 1:
                line[x] = (line[x] + left) & 255
            elif way == 2:
                line[x] = (line[x] + up) & 255
            elif way == 3:
                line[x] = (line[x] + (left + up) // 2) & 255
            elif way == 4:
                guess = left + up - corner
                near = min((abs(guess - left), 0, left), (abs(guess - up), 1, up), (abs(guess - corner), 2, corner))
                line[x] = (line[x] + near[2]) & 255
        found += [tuple(line[x:x + 3]) for x in range(0, row, step)]
        before = line
    return width, height, found


with tempfile.TemporaryDirectory() as data:
    model = os.path.join(data, "model.fission")

    # 1. Save, close, open again: the same recipe, nothing left to save.
    run(data, "put:cylinder;put:sphere;save:%s;expectmodified:0" % model)
    check(os.path.exists(model), "the file was not written")
    check(not [f for f in os.listdir(data) if ".tmp-" in f], "a temporary file was left")
    with zipfile.ZipFile(model) as archive:
        names = archive.namelist()
        check({"manifest.json", "document.json", "preview.png"} <= set(names), "parts missing: %s" % names)
        check(archive.read("preview.png")[:4] == b"\x89PNG", "the preview is not a picture")
        # The picture is the 3D view alone: not as wide as the window (1280 x 800), at most 320 px,
        # nothing of the blue buttons of the interface in it, and the bodies are there.
        width, height, colours = pixels(archive.read("preview.png"))
        check(max(width, height) == 320 and width / height < 1.4, "the preview is %d x %d" % (width, height))
        buttons = sum(1 for r, g, b in colours if r < 70 and b > 190)
        check(buttons < 60, "%d pixels of the preview look like buttons" % buttons)
        check(sum(1 for c in colours if min(c) > 120) > 100, "no body in the preview")
        manifest = json.loads(archive.read("manifest.json"))
        check(manifest["formatVersion"] == 14 and "document.json" in manifest["checksums"], "manifest")
        document = json.loads(archive.read("document.json"))
        check([f["type"] for f in document["features"]] == ["box", "cylinder", "sphere"], "recipe in file")
    run(data, "recipe:box,cylinder,sphere;expectmodified:0", model)       # opened by argument
    run(data, "open:%s;recipe:box,cylinder,sphere;expectmodified:0" % model)  # opened by the menu path

    # 2. A change after opening is saved on a clean end (no question asked) ...
    run(data, "put:cone;expectmodified:1", model)
    run(data, "recipe:box,cylinder,sphere,cone;expectmodified:0", model)

    # 3. kill -9 after the autosave: the next start offers the work, restoring brings it back.
    crash_data = os.path.join(data, "crash")
    os.makedirs(crash_data)
    run(crash_data, "put:cylinder;put:cone;autosave;crash", expect_killed=True)
    rescue = os.path.join(crash_data, "recovery")
    check(any(f.endswith(".fission") for f in os.listdir(rescue)), "no rescue file after the crash")
    run(crash_data, "rescue:restore;recipe:box,cylinder,cone;expectmodified:1")

    # 4. Quitting a project that was never saved keeps it as rescue work.
    quit_data = os.path.join(data, "quit")
    os.makedirs(quit_data)
    run(quit_data, "put:cylinder;expectmodified:1")
    run(quit_data, "rescue:restore;recipe:box,cylinder")

    # 5. Export: the files are what a slicer expects.
    out3mf = os.path.join(data, "out.3mf")
    outstl = os.path.join(data, "out.stl")
    run(data, "put:cylinder;export:%s;export:%s" % (out3mf, outstl))
    with zipfile.ZipFile(out3mf) as archive:
        text = archive.read("3D/3dmodel.model").decode()
        check(text.count("<object ") == 2, "3MF should hold two objects")
        check("basematerials" in text and "displaycolor" in text, "3MF has no colours")
    size = os.path.getsize(outstl)
    with open(outstl, "rb") as stl:
        stl.seek(80)
        count = int.from_bytes(stl.read(4), "little")
    check(size == 84 + 50 * count and count > 12, "STL size does not fit its triangle count")

    # 6. Settings are kept between starts: mouse style and soft shadows chosen in the menu.
    prefs = os.path.join(data, "prefs")
    os.makedirs(prefs)
    run(prefs, "menu:mouse.blender;menu:softshadows;expectpref:mouseStyle,blender;expectpref:softShadows,false")
    check("mouseStyle=blender" in open(os.path.join(prefs, "settings.ini")).read(), "settings.ini")
    run(prefs, "expectpref:mouseStyle,blender;expectpref:softShadows,false")

    # 7. The language changes while the program runs; the settings page opens without errors.
    lang = os.path.join(data, "lang")
    os.makedirs(lang)
    run(lang, "expecttr:SettingsPage,Settings,Settings;setpref:language,de;"
              "expecttr:SettingsPage,Settings,Einstellungen;setpref:language,en;"
              "expecttr:SettingsPage,Settings,Settings;menu:settings;setpref:uiScale,150;"
              "expectpref:uiScale,150;setpref:uiScale,100")

    # 8. The first start asks language, printer, mouse; skipping or finishing is remembered.
    first = os.path.join(data, "first")
    os.makedirs(first)
    run(first, "expectpref:firstRunDone,false;clickitem:firstRunNext;clickitem:firstRunNext;"
               "clickitem:firstRunNext;clickitem:firstRunNext;expectpref:firstRunDone,true", first_run=True)
    run(first, "expectpref:firstRunDone,true", first_run=True)
    skipped = os.path.join(data, "skipped")
    os.makedirs(skipped)
    run(skipped, "clickitem:firstRunLater;expectpref:firstRunDone,true", first_run=True)

    # 9. The start page: an example opens as a new project, a recent file opens, "New" is empty.
    run(data, "clickitem:startExample_keychain;recipe:box,cylinder,combine,text;expectmodified:0",
        start_page=True)
    run(data, "clickitem:startRecent_0;recipe:box,cylinder,sphere,cone;expectmodified:0;"
               "expectmenu:recent,1",
        start_page=True)
    run(data, "clickitem:startNew;recipe:;expectmodified:0", start_page=True)
    for example in ("box-with-hole", "star"):
        run(data, "example:%s;expectmodified:0" % example)

    # 10. Several documents: tabs keep their own steps; closing saves; Ctrl+W logic.
    tabs = os.path.join(data, "tabs")
    os.makedirs(tabs)
    one = os.path.join(tabs, "one.fission")
    two = os.path.join(tabs, "two.fission")
    run(tabs, "put:cylinder;save:%s;clickitem:tabNew;recipe:;put:sphere;save:%s;recipe:sphere;"
              "clickitem:tab_0;recipe:box,cylinder;clickitem:tab_1;recipe:sphere;"
              "clickitem:tabClose_1;recipe:box,cylinder;expectmodified:0" % (one, two))
    # Tabs that were never saved stay as rescue work when the program ends.
    run(tabs, "put:cone;clickitem:tabNew;put:star;clickitem:tabNew;recipe:")
    run(tabs, "rescue:restore;rescue:restore;expectmodified:1")

    # 11. The command search finds things by everyday words, through the program's own catalogue.
    run(data, "search:kanten verrunden,menu.round;search:bohren,menu.drillHole;search:hohl,menu.shell;"
              "search:namen,shape.text;search:verschiben,tool.move;search:grosse,tool.size;"
              "search:round edges,menu.round;search:drill,menu.drillHole;search:rotate,tool.rotate;"
              "search:speichern,menu.save;search:rückgängig,menu.undo;search:kugel,shape.sphere;"
              "runcommand:tool.rotate;runcommand:menu.settings;runcommand:menu.mirror")

    # 12. The hint line and the message catalogue.
    run(data, "menu:new;expecthint:Start with a shape;"
              "expectmessage:parameterOutOfRange,width,must be bigger than zero;"
              "expectmessage:parameterOutOfRange,wall,thinner than the radius;"
              "expectmessage:combineEmpty,,do not overlap;"
              "expectmessage:fontNotFound,Foo,is not on this computer;"
              "expectmessage:cancelled,,newer change")

    # 13. A project that does not open: the log of the test says why, also for what Git LFS leaves
    # in place of a file that was never fetched.
    pointer = os.path.join(data, "pointer.fission")
    with open(pointer, "w", encoding="utf-8") as file:
        file.write("version https://git-lfs.github.com/spec/v1\noid sha256:%s\nsize 9000\n" % ("0" * 64))
    for path, reason in ((pointer, "placeholder of Git LFS"), (os.path.join(data, "none.fission"), "cannot be read")):
        result = run(data, "open:%s" % path, expect_failure=True)
        said = result.stdout + result.stderr  # xvfb-run puts both into one
        check(reason in said, "%s: %s" % (path, said))

print("OK")
