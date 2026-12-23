#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of what the export card shows and saves as a picture, through the real program (AP-3.8).

Usage: e2e_export_view.py <fission359> <picture folder> [runner...]
"""

import os
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

APP, PICTURES = sys.argv[1], sys.argv[2]
RUNNER = sys.argv[3:]
# Where the bodies are in the window of 1280 x 800: right of the lists, left of the card.
AREA = (400, 250, 820, 620)


def fail(message):
    print("FAILED:", message)
    sys.exit(1)


def check(condition, message):
    if not condition:
        fail(message)


def run(data, picture, actions, *extra, language="en"):
    path = os.path.join(PICTURES, picture)
    env = dict(os.environ, FISSION_DATA_DIR=data, FISSION_PARK_WINDOW="1")
    command = RUNNER + [APP, *extra, "--smoke-test", path, "--language", language, "--size", "1280x800",
                        "--camera=35,30,130", "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        fail("exit code %s for %r\n%s%s" % (result.returncode, actions, result.stdout, result.stderr))
    for line in (result.stdout + result.stderr).splitlines():
        if "ExportCard.qml" in line or "Main.qml" in line:
            fail(line)
    return pixels(path)


def pixels(path):
    """(width, height, rows of pixels, bytes per pixel) of an 8 bit PNG without interlacing, as Qt writes it."""
    with open(path, "rb") as file:
        png = file.read()
    check(png[:4] == b"\x89PNG", "%s is not a PNG" % path)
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
    check(depth == 8 and colour in (2, 6), "unexpected kind of PNG: %s" % (header,))
    step = 3 if colour == 2 else 4
    raw, row = zlib.decompress(packed), width * step
    before, rows = bytearray(row), []
    for y in range(height):
        start = y * (row + 1)
        way, line = raw[start], bytearray(raw[start + 1:start + 1 + row])
        for x in range(row if way else 0):
            left = line[x - step] if x >= step else 0
            up = before[x]
            corner = before[x - step] if x >= step else 0
            if way == 1:
                guess = left
            elif way == 2:
                guess = up
            elif way == 3:
                guess = (left + up) // 2
            else:
                first = left + up - corner
                guess = min((abs(first - left), 0, left), (abs(first - up), 1, up),
                            (abs(first - corner), 2, corner))[2]
            line[x] = (line[x] + guess) & 255
        rows.append(line)
        before = line
    return width, height, rows, step


def different(one, other):
    """How many pixels of the area with the bodies are clearly others."""
    count = 0
    for y in range(AREA[1], AREA[3]):
        a, b = one[2][y], other[2][y]
        for x in range(AREA[0], AREA[2]):
            if max(abs(a[x * one[3] + k] - b[x * other[3] + k]) for k in range(3)) > 24:
                count += 1
    return count


with tempfile.TemporaryDirectory() as data:
    bodies = "put:cylinder;put:sphere;menu:selectnone;"
    # The triangles are there with the switch, and gone with the card.
    plain = run(data, "window-export-plain.png", bodies + "menu:export;wait:1500")
    shown = run(data, "window-export-net-dark.png", bodies + "menu:export;clickitem:showTriangles;wait:2500",
                language="de")
    closed = run(data, "window-export-net-closed.png",
                 bodies + "menu:export;clickitem:showTriangles;wait:2500;menu:export;wait:800;menu:export;"
                          "clickitem:showTriangles;wait:1500")
    check(different(plain, shown) > 2000, "no net to see: %d pixels" % different(plain, shown))
    check(different(plain, closed) < 300, "the net stays: %d pixels" % different(plain, closed))
    # The card is longer than this window: its choices scroll, the button is still in sight.
    blue = sum(1 for y in range(650, 770) for x in range(940, 1250)
               if shown[2][y][x * shown[3]] < 80 and shown[2][y][x * shown[3] + 2] > 180)
    check(blue > 1000, "no button to export: %d blue pixels" % blue)
    # Fewer triangles in "coarse".
    coarse = run(data, "window-export-net-light.png",
                 bodies + "menu:export;clickitem:showTriangles;clickitem:segment_coarse;wait:2500",
                 "--theme", "light")
    light = run(data, "window-export-light.png", bodies + "menu:export;wait:1500", "--theme", "light")
    check(500 < different(light, coarse) < different(plain, shown),
          "coarse: %d, normal: %d pixels" % (different(light, coarse), different(plain, shown)))

    # The card for a picture: the width is typed.
    typed = "clickitem:segment_image;focus:pictureWidth;key:Ctrl+A;key:8;key:0;key:0;key:Return;"
    run(data, "window-export-picture-dark.png", bodies + "menu:export;" + typed + "clickitem:pictureTransparent",
        language="de")
    run(data, "window-export-picture-light.png", bodies + "menu:export;clickitem:segment_image", "--theme", "light")

    # The cards for games, web and AR; the files are written with the names of the bodies.
    run(data, "window-export-game.png", bodies + "search:unity,menu.export;search:iphone,menu.export;menu:export;"
        "clickitem:segment_game;wait:1500", language="de")
    glb, usdz = os.path.join(data, "scene.glb"), os.path.join(data, "scene.usdz")
    run(data, "window-export-glb.png", bodies + "export:%s" % glb)
    run(data, "window-export-usdz.png", bodies + "export:%s" % usdz)
    # On its own: a finished export closes the card.
    run(data, "window-export-web.png", bodies + "menu:export;clickitem:segment_web;clickitem:segment_usdz;wait:1500",
        "--theme", "light")
    with open(glb, "rb") as file:
        magic, version, length = struct.unpack("<4sII", file.read(12))
    check(magic == b"glTF" and version == 2 and length == os.path.getsize(glb), "no GLB file")
    with zipfile.ZipFile(usdz) as archive:
        check(archive.testzip() is None and archive.namelist() == ["model.usda"], "no USDZ file")
        check(archive.read("model.usda").count(b"def Mesh") == 3, "not three bodies in the USDZ file")

    # The picture has the typed width, a transparent background, and no lines of the net.
    picture = os.path.join(PICTURES, "export-picture.png")
    run(data, "window-export-picture-saved.png",
        bodies + "menu:export;clickitem:showTriangles;wait:2000;share:%s,w1000,transparent" % picture)
    width, height, rows, step = pixels(picture)
    check(width == 1000 and step == 4 and rows[0][3] == 0 and rows[-1][-1] == 0,
          "%d x %d, %d bytes per pixel" % (width, height, step))
    solid = sum(1 for row in rows for x in range(width) if row[x * 4 + 3] == 255)
    check(0.05 < solid / (width * height) < 0.9, "the bodies cover %d pixels" % solid)

print("OK")
