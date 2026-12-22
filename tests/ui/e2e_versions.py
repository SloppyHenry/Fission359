#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of the version history through the real program (AP-5.7a).

Saves several times, restores a version and opens one as a copy with clicks on the card, and
removes all of them. Usage: e2e_versions.py <fission359> <picture folder> [runner...]
"""

import json
import os
import subprocess
import sys
import tempfile
import zipfile

APP = sys.argv[1]
PICTURES = sys.argv[2]
RUNNER = sys.argv[3:]


def fail(message):
    print("FAILED:", message)
    sys.exit(1)


def run(data, picture, actions, *extra, language="en"):
    env = dict(os.environ, FISSION_DATA_DIR=data, FISSION_PARK_WINDOW="1")
    command = RUNNER + [APP, *extra, "--smoke-test", os.path.join(PICTURES, picture), "--language", language,
                        "--size", "1280x800", "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=120)
    if result.returncode != 0:
        fail("exit code %s for %r\n%s%s" % (result.returncode, actions, result.stdout, result.stderr))
    # A mistake in the card shows up as a warning of the QML engine.
    for line in (result.stdout + result.stderr).splitlines():
        if "VersionsCard.qml" in line:
            fail(line)


with tempfile.TemporaryDirectory() as data:
    model = os.path.join(data, "model.fission")

    # Three states: the list shows two versions, the newest first.
    run(data, "window-versions.png",
        "put:cylinder;save:%s;put:sphere;save:%s;put:cone;save:%s;expectversions:2;menu:versions;wait:1200"
        % (model, model, model))
    with zipfile.ZipFile(model) as archive:
        if archive.testzip() is not None:
            fail("the file is not a sound ZIP")
        names = archive.namelist()
        manifest = json.loads(archive.read("manifest.json"))
        document = json.loads(archive.read("document.json"))
        # What older programs go by: they check exactly the parts the manifest lists, read the
        # document and `assets/`, and take no notice of anything else.
        listed = {"manifest.json", *manifest["checksums"]}
        rest = [name for name in names if name not in listed]
        if manifest["formatVersion"] != document["formatVersion"] or not rest or not all(n.startswith("versions/") for n in rest):
            fail("the history is not kept apart from the project: %s" % names)
        if any(name.startswith("versions/") for name in listed):
            fail("the manifest lists versions: older programs would call the file damaged")

    # Restore the oldest one: one step, undo brings the last state back.
    run(data, "window-versions-restored.png",
        "menu:versions;wait:800;clickitem:versionRestore_1;expecthint:restored;recipe:box,cylinder;"
        "expectundo:restoreVersion;expectmodified:1;menu:undo;recipe:box,cylinder,sphere,cone;expectmodified:0;"
        "menu:redo;recipe:box,cylinder;menu:undo;expectmodified:0", model)

    # Open one as a copy: a tab of its own; the project keeps its state.
    run(data, "window-versions-copy.png",
        "menu:versions;wait:800;clickitem:versionCopy_0;recipe:box,cylinder,sphere;expecttab:1,2;"
        "expectmodified:1;clickitem:tab_0;recipe:box,cylinder,sphere,cone;expectmodified:0", model)

    # Remove all: asked in the card, then they are gone and the project is still there. The search
    # finds the card by everyday words.
    run(data, "window-versions-ask.png",
        "search:zeitreise,menu.versions;search:version history,menu.versions;menu:versions;wait:800;"
        "clickitem:versionsRemove;wait:300;expectversions:2", model, language="de")
    run(data, "window-versions-removed.png",
        "menu:versions;wait:800;clickitem:versionsRemove;clickitem:versionsRemoveYes;wait:600;"
        "expectversions:0;recipe:box,cylinder,sphere,cone;expectmodified:0", model)

print("OK")
