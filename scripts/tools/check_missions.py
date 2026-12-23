#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the mission files (AP-5.1), without building the program.

For every apps/fission359/resources/missions/*.json: all sentences are there in German and in
English, every condition can be read and asks only what the read model knows, and what a step
points at exists in the interface (`objectName`) or is a step type. The unit test "every mission of
the program can be read ..." checks the same with the real engine; this script says it at once.

Usage: check_missions.py [repository root | mission.json ...]
"""

import json
import re
import sys
from pathlib import Path

arguments = [Path(a) for a in sys.argv[1:]]
root = Path(__file__).resolve().parents[2]
if arguments and arguments[0].is_dir():
    root = arguments.pop(0)
files = arguments or sorted((root / "apps/fission359/resources/missions").glob("*.json"))

problems = []

qml = "\n".join(p.read_text(encoding="utf-8") for p in sorted((root / "apps/fission359/qml").glob("*")) if p.is_file())
literal_names = set(re.findall(r'objectName:\s*"([^"]+)"\s*(?:$|[,}/])', qml, re.M))
prefixes = set(re.findall(r'objectName:\s*(?:[^"\n]*\?\s*)?"([A-Za-z]+_)"\s*\+', qml))
sources = "\n".join(p.read_text(encoding="utf-8") for p in sorted((root / "src/features/src").glob("*.cpp")))
feature_words = set(re.findall(r'"([A-Za-z][A-Za-z0-9]*)"', sources))
icons = (root / "apps/fission359/qml/icons.js").read_text(encoding="utf-8")

PLACES = {"top", "bottom", "left", "right", "front", "back"}
GENERAL = {"exists", "hole", "colour"} | PLACES
STEP = GENERAL | {"type", "broken"}
BODY = GENERAL | {"width", "depth", "height", "volume"}
PLAIN = {"bodies.count", "bodies.holes", "bodies.colours", "steps.count", "measures.count",
         "selection.count", "selection.kind", "tool", "flyout", "card", "sketch.open", "sketch.tool",
         "printcheck.light", "project.saved", "project.exported"}
FUNCTIONS = {"abs", "min", "max", "sqrt", "sin", "cos", "tan", "round"}
TOKEN = re.compile(r"""\s*(?:(?P<number>\d+(?:\.\d+)?)|(?P<word>'[^']*'|"[^"]*")|(?P<name>[A-Za-z_]\w*)"""
                   r"""|(?P<sign>==|!=|<=|>=|[<>()+\-*/.,]))""")


class Mistake(Exception):
    pass


class Reader:
    """The grammar of src/core/src/condition.cpp, only to find mistakes."""

    def __init__(self, text):
        self.tokens, at = [], 0
        text = text.rstrip()
        while at < len(text):
            found = TOKEN.match(text, at)
            if not found:
                raise Mistake("unreadable at %r" % text[at:at + 12])
            self.tokens.append((found.lastgroup, found.group(found.lastgroup)))
            at = found.end()
        self.at = 0

    def peek(self):
        return self.tokens[self.at] if self.at < len(self.tokens) else ("end", "")

    def take(self, *wanted):
        kind, text = self.peek()
        if wanted and text not in wanted:
            raise Mistake("expected %s, found %r" % (" or ".join(wanted), text))
        self.at += 1
        return kind, text

    def whole(self):
        self.either()
        if self.peek()[0] != "end":
            raise Mistake("%r is left over" % self.peek()[1])

    def either(self):
        self.single()
        while self.peek()[1] in ("and", "or"):
            self.take()
            self.single()

    def single(self):
        while self.peek()[1] == "not":
            self.take()
        self.sum()
        if self.peek()[1] in ("==", "!=", "<", "<=", ">", ">="):
            self.take()
            self.sum()

    def sum(self):
        self.value()
        while self.peek()[1] in ("+", "-", "*", "/"):
            self.take()
            self.value()

    def value(self):
        while self.peek()[1] in ("-", "+"):
            self.take()
        kind, text = self.take()
        if kind in ("number", "word") or text in ("true", "false"):
            return
        if text == "(":
            self.either()
            self.take(")")
        elif kind == "name" and text in FUNCTIONS and self.peek()[1] == "(":
            self.take("(")
            self.sum()
            while self.peek()[1] == ",":
                self.take()
                self.sum()
            self.take(")")
        elif kind == "name" and text not in ("and", "or", "not"):
            self.query(text)
        else:
            raise Mistake("a value is missing before %r" % text)

    def query(self, first):
        argument = None
        if self.peek()[1] == "(":
            self.take("(")
            argument = self.take()[1]
            self.take(")")
        rest = []
        while self.peek()[1] == ".":
            self.take(".")
            rest.append(self.take()[1])
        asked = ".".join([first] + rest)
        if argument is None:
            if asked not in PLAIN:
                raise Mistake("%s is not known" % asked)
            return
        if len(rest) != 1:
            raise Mistake("%s(%s) needs one value after it" % (first, argument))
        if argument not in ("last", "chosen") and argument not in feature_words:
            raise Mistake("there is no step type %s" % argument)
        known = {"step": STEP | feature_words, "body": BODY, "steps": {"count"}}.get(first)
        if known is None or rest[0] not in known:
            raise Mistake("%s(%s).%s is not known" % (first, argument, rest[0]))


def check_text(where, value):
    if not isinstance(value, dict) or set(value) != {"de", "en"} or not all(
            isinstance(v, str) and v.strip() for v in value.values()):
        problems.append("%s: needs a sentence in de and in en" % where)


def check_condition(where, text):
    try:
        Reader(text if isinstance(text, str) else "").whole()
    except Mistake as mistake:
        problems.append("%s: %s" % (where, mistake))


def check_highlight(where, value):
    if isinstance(value, dict):
        if value.get("step") not in feature_words | {"last", "chosen"}:
            problems.append("%s: there is no step type %s" % (where, value.get("step")))
        if value.get("at", "middle") not in PLACES | {"middle"}:
            problems.append("%s: %s is not a place" % (where, value.get("at")))
        return
    if value in literal_names:
        return
    prefix, _, rest = value.partition("_")
    # A list of the interface: "shape_" + type. The rest is a number, or a word that is there.
    if prefix + "_" in prefixes and (rest.isdigit() or rest in feature_words or '"%s"' % rest in qml):
        return
    problems.append("%s: nothing in the interface is called %s" % (where, value))


ids = {}
for path in files:
    name = path.name
    try:
        mission = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as error:
        problems.append("%s: %s" % (name, error))
        continue
    if mission.get("id") != path.stem:
        problems.append("%s: the id must be the name of the file" % name)
    if mission.get("number") in ids:
        problems.append("%s: has the same number as %s" % (name, ids[mission.get("number")]))
    ids[mission.get("number")] = name
    if not re.search(r"\b%s\b" % re.escape(mission.get("icon", "learn")), icons):
        problems.append("%s: there is no icon %s" % (name, mission.get("icon")))
    for key in ("title", "description", "finished"):
        check_text("%s: %s" % (name, key), mission.get(key))
    if not mission.get("steps"):
        problems.append("%s: has no steps" % name)
    for number, step in enumerate(mission.get("steps", []), 1):
        where = "%s: step %d" % (name, number)
        for key in ("title", "text"):
            check_text("%s: %s" % (where, key), step.get(key))
        for key in ("reward", "hint"):
            if key in step:
                check_text("%s: %s" % (where, key), step[key])
        check_condition("%s: condition" % where, step.get("condition"))
        for detour in step.get("wrongWay", []):
            check_condition("%s: wrongWay" % where, detour.get("when"))
            check_text("%s: wrongWay" % where, detour.get("text"))
        targets = step.get("highlight", [])
        for target in targets if isinstance(targets, list) else [targets]:
            check_highlight("%s: highlight" % where, target)

if problems:
    print("\n".join(problems))
    sys.exit(1)
print("OK: %d missions speak German and English, ask what is known and point at what is there." % len(files))
