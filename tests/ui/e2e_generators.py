#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of the generators through the real program (AP-4.8).

Usage: e2e_generators.py <fission359> <picture folder> [runner...]

First part: step 1 of flow C (docs/02-ux-konzept.md §15), the Christmas star.
"""

import json
import os
import subprocess
import sys
import tempfile
import zipfile

APP, PICTURES = sys.argv[1], sys.argv[2]
RUNNER = sys.argv[3:]


def fail(message):
    print("FAILED:", message)
    sys.exit(1)


def check(condition, message):
    if not condition:
        fail(message)


def run(data, picture, actions, *extra, language="en", size="1280x800"):
    env = dict(os.environ, FISSION_DATA_DIR=data, FISSION_PARK_WINDOW="1")
    command = RUNNER + [APP, *extra, "--smoke-test", os.path.join(PICTURES, picture), "--language", language,
                        "--size", size, "--simulate", actions]
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        fail("exit code %s for %r\n%s%s" % (result.returncode, actions, result.stdout, result.stderr))
    for line in (result.stdout + result.stderr).splitlines():
        if any(name in line for name in ("GeneratorPanel.qml", "GeneratorCatalog.qml", "DecorateFlyout.qml",
                                         "RightPanel.qml", "ViewOverlay.qml", "Binding loop")):
            fail(line)


def step_of(path, kind):
    with zipfile.ZipFile(path) as archive:
        document = json.loads(archive.read("document.json"))
    steps = [step for step in document["features"] if step["type"] == kind]
    check(len(steps) == 1, "%d steps of the type %s" % (len(steps), kind))
    return {name: value["expression"] if isinstance(value, dict) else value
            for name, value in steps[0]["params"].items()}


with tempfile.TemporaryDirectory() as data:
    model = os.path.join(data, "model.fission")

    # Flow C, step 1: Deko > Generatoren > Stern, 8 points, 70, 35, 6, pointed ridges.
    # First other values from the gallery, so that every one of the five is really set by hand.
    run(data, "window-generator-star.png",
        "flyout:decorate;clickitem:generator_starGenerator;recipe:box,starGenerator;expectundo:addFeature;"
        "clickitem:generatorVariant_2;expectundo:generatorVariant;"
        "focus:points;key:Ctrl+A;typetext:8;focus:outerDiameter;key:Ctrl+A;typetext:70;"
        "focus:innerDiameter;key:Ctrl+A;typetext:35;focus:height;key:Ctrl+A;typetext:6;"
        "clickitem:switch_tapered;wait:1500;save:%s" % model, language="de", size="1280x1100")
    star = step_of(model, "starGenerator")
    wanted = {"points": 8, "outerDiameter": 70, "innerDiameter": 35, "height": 6, "tapered": 1}
    found = {name: float(star[name]) for name in wanted}
    check(found == wanted, "the star of flow C has %s" % found)

    # The dice: one step, undo brings the values back. A pulled slider is one step as well.
    run(data, "window-generator-surprise.png",
        "step:1;clickitem:generatorSurprise;expectundo:surprise;save:%s" % model, model)
    thrown = step_of(model, "starGenerator")
    check(thrown != star, "the dice changed nothing")
    check(thrown["x"] == star["x"] and thrown["y"] == star["y"], "the dice moved the star")
    run(data, "window-generator-undo.png",
        "step:1;runcommand:menu.surprise;expectundo:surprise;menu:undo;dragitem:slider_points,60;"
        "expectundo:setValue;save:%s" % model, model)
    slid = step_of(model, "starGenerator")
    check(float(slid["points"]) > 13, "the slider left %s points" % slid["points"])
    check(all(slid[name] == thrown[name] for name in ("outerDiameter", "height", "tapered", "x", "y")),
          "undo did not bring the values back: %s, before %s" % (slid, thrown))

    # The gear through the command search, with a hub; its palette group; the words of both.
    run(data, "window-generator-gear.png",
        "search:zahnrad,generator.gear;search:cogwheel,generator.gear;search:zierstern,generator.starGenerator;"
        "search:stern,shape.star;search:überrasch mich,menu.surprise;"
        "runcommand:generator.gear;recipe:box,gear;clickitem:generatorVariant_2;wait:1500;save:%s" % model,
        language="de", size="1280x1100")
    gear = step_of(model, "gear")
    check(float(gear["teeth"]) == 24 and float(gear["module"]) == 1.5 and float(gear["hubHeight"]) == 6,
          "the tile gave %s" % gear)
    run(data, "window-generator-flyout.png", "flyout:decorate", model, language="de")
    # A value out of its limits: help in plain words, with the largest that works.
    run(data, "window-generator-help.png",
        "step:1;focus:bore;key:Ctrl+A;typetext:60;clickitem:problemBadge;wait:800", model, language="de")
    run(data, "window-generator-helped.png",
        "step:1;focus:bore;key:Ctrl+A;typetext:60;clickitem:problemBadge;clickitem:problemAction_useMaximum;"
        "near:bore,14.4", model, language="de")

    # The other generators: each from its tile, with a picture of its own.
    def alone(kind, picture, actions, bodies=1):
        """A new model with nothing but that generator; gives its values."""
        run(data, picture, "selectall;menu:delete;flyout:decorate;clickitem:generator_%s;%swait:1500;save:%s"
            % (kind, actions, model), language="de", size="1280x1100")
        with zipfile.ZipFile(model) as archive:
            document = json.loads(archive.read("document.json"))
        made = next(step for step in document["features"] if step["type"] == kind)
        check(len(made["outputs"]) == bodies, "%s made %s" % (kind, made["outputs"]))
        # Two bodies of one step are moved by steps of their own.
        places = [step for step in document["features"] if step["type"] == "place"]
        check(len(places) == (bodies if bodies > 1 else 0), "%s has %d places" % (kind, len(places)))
        return {name: float(value["expression"]) for name, value in made["params"].items()}

    box = alone("boxWithLid", "window-generator-box.png",
                "recipe:boxWithLid,place,place;clickitem:switch_sliding;expectundo:setValue;", bodies=2)
    check(box["sliding"] == 1, "the lid does not slide: %s" % box)
    # A part that is chosen in the view leads back to the sizes.
    run(data, "window-generator-box-part.png",
        "step:1;clickitem:toGenerator;focus:width;key:Ctrl+A;typetext:100;save:%s" % model, model, language="de")
    check(float(step_of(model, "boxWithLid")["width"]) == 100, "the width did not arrive")

    # Tab out of a field to a switch: the window must not go round in circles about who has the keyboard.
    run(data, "window-generator-tab.png",
        "selectall;menu:delete;flyout:decorate;clickitem:generator_starGenerator;focus:height;key:Ctrl+A;typetext:7;"
        "key:Tab;wait:500;save:%s" % model, language="de")
    check(float(step_of(model, "starGenerator")["height"]) == 7, "Tab did not take the value over")

    vase = alone("vase", "window-generator-vase.png", "clickitem:generatorVariant_2;expectundo:generatorVariant;")
    check(vase["corners"] == 12 and vase["twist"] == 45, "the tile gave %s" % vase)
    # AP-5.11: belly and neck go up and down on the side of the vase; another outline at the top, waves.
    # Pulled further than it can be printed, the handle stands and says why.
    side = ["--camera=20,12,420"]
    run(data, "window-generator-vase-top.png",
        "selectall;menu:delete;flyout:decorate;clickitem:generator_vase;tool:size;grab:bellyHeight,0,-30,6;"
        "expectundo:setValue;clickitem:switch_topOwn;focus:topCorners;key:Ctrl+A;typetext:6;"
        "focus:topFluting;key:Ctrl+A;typetext:100;focus:waves;key:Ctrl+A;typetext:0;key:Tab;wait:1500;save:%s" % model,
        *side, language="de", size="1280x1100")
    shaped = step_of(model, "vase")
    check(float(shaped["bellyHeight"]) > 42, "the belly stayed at %s" % shaped["bellyHeight"])
    check(float(shaped["topCorners"]) == 6 and float(shaped["topFluting"]) == 100, "the top is %s" % shaped)
    run(data, "window-generator-vase-waves.png",
        "step:0;clickitem:switch_topOwn;focus:waves;key:Ctrl+A;typetext:8;key:Tab;wait:5000", model, "--camera=20,35,420", language="de", size="1280x1100")
    run(data, "window-generator-vase-stop.png",
        "step:0;tool:size;grab:bellyDiameter,300,0,10,hold;expecttext:handleStopReason,Weiter geht es nicht",
        model, *side, language="de")
    bauble = alone("bauble", "window-generator-bauble.png", "clickitem:generatorVariant_2;", bodies=2)
    check(bauble["rings"] == 3, "the tile gave %s" % bauble)
    flake = alone("snowflake", "window-generator-snowflake.png",
                  "clickitem:generatorVariant_2;clickitem:generatorSurprise;expectundo:surprise;menu:undo;")
    check(flake["seed"] == 12, "undo left %s" % flake)

    run(data, "window-generator-words.png",
        "search:schiebedeckel,generator.boxWithLid;search:blumenvase,generator.vase;"
        "search:christbaumkugel,generator.bauble;search:eiskristall,generator.snowflake;search:schneeflocke,generator.snowflake", language="de")

print("OK")
