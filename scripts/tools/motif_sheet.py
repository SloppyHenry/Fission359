#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws contact sheets of the motifs with their names, to look at them all at once.

Usage: motif_sheet.py [category ...]
Writes build/motifs/<category>.svg from the files in resources/motifs/; open them in a browser.
"""

import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape

ROOT = Path(__file__).resolve().parents[2]
CELL, TEXT, COLUMNS = 200, 34, 6


def main():
    wanted = sys.argv[1:]
    out = ROOT / "build/motifs"
    out.mkdir(parents=True, exist_ok=True)
    for folder in sorted(p for p in (ROOT / "resources/motifs").iterdir() if p.is_dir()):
        if wanted and folder.name not in wanted:
            continue
        files = sorted(folder.glob("*.svg"))
        rows = -(-len(files) // COLUMNS)
        wide, high = COLUMNS * CELL, rows * (CELL + TEXT)
        parts = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d">' % (wide, high),
                 '<rect width="100%" height="100%" fill="#c9ced6"/>']
        for i, file in enumerate(files):
            text = file.read_text(encoding="utf-8")
            x, y = i % COLUMNS * CELL, i // COLUMNS * (CELL + TEXT)
            view = re.search(r'viewBox="0 0 (\S+) (\S+)"', text)
            w, h = float(view[1]), float(view[2])
            body = text[text.index("</metadata>") + 11:text.rindex("</svg>")]
            tiles = 2 if folder.name == "patterns" else 1  # shows whether they join
            k = min((CELL - 20) / w, (CELL - 20) / h) / tiles
            for n in range(tiles * tiles):
                parts.append('<g transform="translate(%.2f %.2f) scale(%.4f)">%s</g>' % (
                    x + (CELL - tiles * w * k) / 2 + n % tiles * w * k,
                    y + (CELL - tiles * h * k) / 2 + n // tiles * h * k, k, re.sub(r' id="[^"]*"', "", body)))
            german = re.search(r'<f:name de="([^"]*)"', text)[1]
            small = re.search(r'min-width="([^"]*)"', text)[1]
            for line, words in ((14, "%s, ab %s mm" % (file.stem, small)), (28, german)):
                parts.append('<text x="%d" y="%d" font-family="sans-serif" font-size="12" text-anchor="middle">%s</text>'
                             % (x + CELL // 2, y + CELL + line - 4, escape(words, {"&amp;": "&"})))
        (out / (folder.name + ".svg")).write_text("\n".join(parts + ["</svg>", ""]), encoding="utf-8")
        print("%s: %d" % (out / (folder.name + ".svg"), len(files)))


if __name__ == "__main__":
    main()
