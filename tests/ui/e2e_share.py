#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of coloured faces, materials and sharing through the real program (AP-3.4, AP-5.5).

Usage: e2e_share.py <fission359> <picture folder> [runner...]
"""

import json
import os
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

APP, PICTURES = sys.argv[1], sys.argv[2]
RUNNER = sys.argv[3:]


def fail(message):
    print("FAILED:", message)
    sys.exit(1)


def check(condition, message):
    if not condition:
        fail(message)


def run(data, picture, actions, *extra, language="en"):
    env = dict(os.environ, FISSION_DATA_DIR=data, FISSION_PARK_WINDOW="1")
    command = RUNNER + [APP, *extra, "--smoke-test", os.path.join(PICTURES, picture), "--language", language,
                        "--size", "1280x800", "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        fail("exit code %s for %r\n%s%s" % (result.returncode, actions, result.stdout, result.stderr))
    for line in (result.stdout + result.stderr).splitlines():
        if any(name in line for name in ("ShareCard.qml", "ColorField.qml", "FilamentWords.qml")):
            fail(line)


def size_of(path):
    with open(path, "rb") as file:
        head = file.read(24)
    check(head[:4] == b"\x89PNG", "%s is not a PNG" % path)
    return struct.unpack(">II", head[16:24])


def pixels(path):
    """(width, height, [(r, g, b, a), ...]) of an 8 bit PNG without interlacing, as Qt writes it."""
    with open(path, "rb") as file:
        png = file.read()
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
    before, found = bytearray(row), []
    for y in range(height):
        start = y * (row + 1)
        way, line = raw[start], bytearray(raw[start + 1:start + 1 + row])
        if way:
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
                else:
                    guess = left + up - corner
                    near = min((abs(guess - left), 0, left), (abs(guess - up), 1, up), (abs(guess - corner), 2, corner))
                    line[x] = (line[x] + near[2]) & 255
        for x in range(0, row, step):
            found.append(tuple(line[x:x + 3]) + ((line[x + 3],) if step == 4 else (255,)))
        before = line
    return width, height, found


def red(pixel):
    return pixel[0] > 90 and pixel[0] > 1.8 * pixel[1] and pixel[0] > 1.8 * pixel[2]


with tempfile.TemporaryDirectory() as data:
    model = os.path.join(data, "model.fission")
    clear, grey, large = (os.path.join(PICTURES, "share-%s.png" % name) for name in ("clear", "grey", "large"))
    film, stopped = os.path.join(PICTURES, "share-turntable.gif"), os.path.join(data, "stopped.gif")

    # One face red: it is seen in the view, in the picture kept in the file and in the shared one.
    # The faces of a box: exactly one of the three that are seen from here is painted.
    paint = ";".join("facecolor:0,%d,#d93f36" % face for face in (1, 2, 3, 4, 5, 6))
    run(data, "window-share-faces.png",
        "bodycolor:0,#3b78d8;%s;share:%s,2,transparent;share:%s,2,neutral;share:%s,4,neutral;"
        "facecolor:0,1,;facecolor:0,2,;facecolor:0,3,;save:%s" % (paint, clear, grey, large, model))
    width, height, found = pixels(clear)
    check(found[0][3] == 0 and found[-1][3] == 0, "the background is not transparent: %s" % (found[0],))
    solid = sum(1 for p in found if p[3] == 255)
    check(0.15 < solid / len(found) < 0.9, "the box covers %d of %d pixels" % (solid, len(found)))
    # Nothing but the red box: no bed, no handles, no blue of a body whose faces are all painted.
    check(sum(1 for p in found if p[3] == 255 and not red(p)) < 0.02 * solid, "more than the red box is in the picture")
    # It fills the picture without touching its edge.
    rows = [y for y in range(height) if any(p[3] for p in found[y * width:(y + 1) * width:3])]
    columns = [x for x in range(width) if any(found[y * width + x][3] for y in range(0, height, 3))]
    check(rows[0] > 0 and rows[-1] < height - 1 and columns[0] > 0 and columns[-1] < width - 1, "the box is cut off")
    check(len(rows) > 0.75 * height or len(columns) > 0.75 * width, "the box is small in the picture")
    neutral = pixels(grey)[2]
    check(neutral[0] == (0xEC, 0xEE, 0xF1, 255), "the neutral background is %s" % (neutral[0],))
    check(abs(size_of(large)[0] - 2 * width) <= 1 and abs(size_of(large)[1] - 2 * height) <= 1,
          "4x is %s, 2x is %s" % (size_of(large), (width, height)))
    with zipfile.ZipFile(model) as archive:
        preview = os.path.join(data, "preview.png")
        with open(preview, "wb") as file:
            file.write(archive.read("preview.png"))
    kept = pixels(preview)[2]
    seen = sum(1 for p in kept if red(p))
    blue = sum(1 for p in kept if p[2] > 90 and p[2] > 1.4 * p[0] and p[1] < 1.2 * p[2])
    check(seen > 100 and blue > 100, "the preview shows %d red and %d blue pixels" % (seen, blue))

    # Names and materials of filaments are kept in the file; every material is seen.
    run(data, "window-share-materials.png",
        "bodycolor:0,#d93f36;put:cylinder;put:sphere;put:cone;put:torus;"
        "filament:3,silk,Mein Silk;filament:4,petg;filament:5,clear;filament:1,marble;filament:7,wood;"
        "expectundo:addFeature;menu:shareimage;save:%s" % model, language="de")
    with zipfile.ZipFile(model) as archive:
        document = json.loads(archive.read("document.json"))
    palette = document["settings"]["palette"]
    check(document["formatVersion"] == 13 and palette[3]["name"] == "Mein Silk" and palette[3]["material"] == "silk"
          and palette[4]["material"] == "petg" and palette[0]["material"] == "plaMatte", "palette: %s" % palette)

    colours = [entry["color"] for entry in palette]
    run(data, "window-share-colours.png",
        "bodycolor:1,%s;bodycolor:2,%s;bodycolor:3,%s;bodycolor:4,%s;save:%s;share:%s,2,neutral;menu:selectnone"
        % (colours[4], colours[5], colours[1], colours[7], model, os.path.join(PICTURES, "share-materials.png")), model)

    # The turntable: one turn, small enough to send around; cancelling leaves no file.
    run(data, "window-share-turntable.png",
        "share:%s,cancel;share:%s;menu:shareturntable;search:drehteller,menu.shareturntable;"
        "search:social media,menu.shareimage" % (stopped, film), model, language="de")
    check(not os.path.exists(stopped), "a cancelled turntable was written")
    with open(film, "rb") as file:
        gif = file.read()
    check(gif[:6] == b"GIF89a" and gif[-1:] == b";" and b"NETSCAPE2.0" in gif, "not an animated GIF")
    check(gif.count(b"\x21\xf9\x04\x04\x0a\x00\x00\x00\x2c") == 30, "not 30 pictures of 1/10 s")
    check(len(gif) <= 5000000, "the turntable has %d bytes" % len(gif))
    print("turntable: %d x %d, %d bytes" % (*struct.unpack("<HH", gif[6:10]), len(gif)))

    # The popup of a filament: name and material (de: the longest words).
    run(data, "window-share-filament.png",
        "step:0;clickitem:context_color;clickitem:filamentEdit", model, language="de")

print("OK")
