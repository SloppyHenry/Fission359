#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of the variants of the named measures through the real program (AP-5.7b).

Adds a variant in the table of measures, names it, switches with a click and with the menu, undoes
that, saves and opens again, and looks at the note about a mistake in a variant that is not shown.
Usage: e2e_variants.py <fission359> <picture folder> [runner...]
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
    # A mistake in the table shows up as a warning of the QML engine.
    for line in (result.stdout + result.stderr).splitlines():
        if "MeasuresPanel.qml" in line or "LeftPanel.qml" in line:
            fail(line)


with tempfile.TemporaryDirectory() as data:
    model = os.path.join(data, "model.fission")

    # Without measures the command says what is missing; with one the first click makes two
    # variants, and the name of the new one is ready to type over.
    run(data, "window-variants.png",
        "menu:measures;measure:Breite,30;clickitem:variantNew;expectvariants:Variante 1=30,*Variante 2=30;"
        "typetext:Groß;measure:Breite,60;expectvariants:Variante 1=30,*Groß=60;"
        "clickitem:variant_0;expectvariants:*Variante 1=30,Groß=60;expectundo:activateVariant;"
        "clickitem:variantRename;typetext:Klein;menu:nextvariant;expectvariants:Klein=30,*Groß=60;"
        "menu:undo;expectvariants:*Klein=30,Groß=60;menu:redo;save:%s;expectmodified:0" % model,
        language="de")
    with zipfile.ZipFile(model) as archive:
        document = json.loads(archive.read("document.json"))
        if document["formatVersion"] != 10 or document["activeVariant"] != "Groß":
            fail("the variants are not in the file: %s" % document)

    # Opened again; switching is a change to save, undo takes it back.
    run(data, "window-variants-opened.png",
        "expectvariants:Klein=30,*Groß=60;expectmodified:0;menu:measures;clickitem:variant_0;"
        "expectvariants:*Klein=30,Groß=60;expectmodified:1;menu:undo;expectmodified:0", model)

    # A mistake in a variant that is not shown is told in the table, and the search finds it all.
    run(data, "window-variants-mistake.png",
        "menu:measures;measure:Breite,Hoehe * 2;clickitem:variant_0;expectvariants:*Klein=30,Groß=Hoehe * 2!;"
        "search:neue variante,menu.newvariant;search:switch variant,menu.nextvariant", model, language="de")

    # Deleting the active one switches to the other, whose values the model then has. (The change
    # before was saved when the program ended.)
    run(data, "window-variants-deleted.png",
        "expectvariants:*Klein=30,Groß=Hoehe * 2!;menu:measures;clickitem:variantDelete;"
        "expectvariants:*Groß=Hoehe * 2!;clickitem:variantDelete;expectvariants:;menu:undo;menu:undo;"
        "expectvariants:*Klein=30,Groß=Hoehe * 2!", model)

print("OK")
