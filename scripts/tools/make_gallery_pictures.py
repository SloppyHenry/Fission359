#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Takes the pictures of the gallery on the start page with the program itself (AP-5.4).

Usage: make_gallery_pictures.py <fission359> [id ...]

Opens every example of resources/inspiration/ (or the ones named) as the start page does, and
writes what the view shows, with a transparent background, to resources/inspiration/<id>/preview.png.
Needs a program that was built with these examples, and a screen (Linux: xvfb-run).
"""

import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

folder = Path(__file__).resolve().parents[2] / "resources/inspiration"
app = sys.argv[1]
known = [example["id"] for example in json.loads((folder / "index.json").read_text(encoding="utf-8"))["examples"]]
wanted = sys.argv[2:] or known
failed = []
for name in wanted:
    if name not in known:
        sys.exit("there is no example " + name)
    with tempfile.TemporaryDirectory() as scratch:
        picture = Path(scratch) / "picture.png"
        # The bars and panels are put away: the view has the proportions of the tiles.
        actions = "gallery:%s;menu:focus;menu:view.home;menu:view.frame;share:%s,w480,transparent" % (name, picture)
        result = subprocess.run(
            [app, "--smoke-test", os.path.join(scratch, "window.png"), "--language", "en", "--size", "1200x860",
             "--simulate", actions],
            env=dict(os.environ, FISSION_DATA_DIR=scratch, FISSION_PARK_WINDOW="1"),
            capture_output=True, text=True, timeout=300)
        if result.returncode != 0 or not picture.is_file():
            failed.append(name)
            print("FAILED: %s\n%s" % (name, (result.stdout + result.stderr)[-1500:]))
            continue
        content = picture.read_bytes()
        (folder / name).mkdir(exist_ok=True)
        (folder / name / "preview.png").write_bytes(content)
        print("%s: %d kB" % (name, len(content) // 1024))
sys.exit(1 if failed else 0)
