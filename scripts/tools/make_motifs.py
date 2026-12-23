#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the motifs of the library (AP-5.9): resources/motifs/<category>/<id>.svg and index.json.

Every motif is drawn by the modules in motifs/, so each run gives the same bytes. index.json is
made from the SVG files, for a quick search.

Usage: make_motifs.py [--only category] [--index]
  --only      writes one category only (the index is made from all files that are there)
  --index     makes the index only
"""

import argparse
import importlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from motifs import reader  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description="Writes the motifs of the library.")
    parser.add_argument("--only")
    parser.add_argument("--index", action="store_true")
    asked = parser.parse_args()
    target = ROOT / "resources/motifs"
    if not asked.index:
        from motifs import model
        names = [asked.only] if asked.only else list(model.CATEGORIES)
        for name in names:
            importlib.import_module("motifs." + name)
            folder = target / name
            folder.mkdir(parents=True, exist_ok=True)
            files = {m.name + ".svg": model.svg_of(m) for m in model.MOTIFS if m.category == name}
            for old in folder.glob("*.svg"):
                # What somebody else drew stays.
                if old.name not in files and reader.entry(old)["author"] == model.AUTHOR:
                    old.unlink()
            for file, text in files.items():
                (folder / file).write_text(text, encoding="utf-8", newline="\n")
            print("%s: %d" % (name, len(files)))
    (target / "index.json").write_text(reader.index_text(target), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
