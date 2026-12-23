# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""What a motif is, and how it becomes an SVG file."""

import math
from xml.sax.saxutils import escape, quoteattr

from .curves import Area, combine, is_line, loop_area
from .sizes import SMALLEST

NAMESPACE = "urn:fission359:motif:1"
AUTHOR, SOURCE, LICENSE = "Fission359 contributors", "own work", "CC0-1.0"

# id: German, English. The order of docs/07-baukaesten.md.
CATEGORIES = {
    "christmas": ("Weihnachten", "Christmas"),
    "winter": ("Winter", "Winter"),
    "easter": ("Ostern", "Easter"),
    "birthday": ("Geburtstag", "Birthday"),
    "love": ("Hochzeit und Liebe", "Wedding and love"),
    "nature": ("Natur und Blumen", "Nature and flowers"),
    "animals": ("Tiere", "Animals"),
    "sky": ("Sterne und Himmel", "Stars and sky"),
    "ornaments": ("Ornamente und Rahmen", "Ornaments and frames"),
    "symbols": ("Symbole", "Symbols"),
    "patterns": ("Muster", "Patterns"),
}

# Colours of common filaments. White is a little less than white: an importer that takes white for
# the paper keeps it.
GREEN, FIR, LIME = "#2e8b57", "#1f6b45", "#8cc152"
RED, PINK, ORANGE, YELLOW, GOLD = "#c8323c", "#ee9fb6", "#ea8435", "#f6d04d", "#dba62f"
BLUE, SKY, NAVY, PURPLE = "#2f74b5", "#a8d4ec", "#27406b", "#8864b0"
WHITE, GREY, DARK = "#f4f2e8", "#9aa4ad", "#36363c"
BROWN, TAN, SAND = "#80502f", "#bd8450", "#ecc99c"

MOTIFS = []
HAIR = 0.02  # an area this small (of a drawing 100 wide) is rounding


def apart(a, b):
    return a[0] >= b[2] or b[0] >= a[2] or a[1] >= b[3] or b[1] >= a[3]


def amount(area):
    return sum(loop_area(loop) for loop in area.loops)


class Layer:
    def __init__(self, name, german, english, colour, area, beside=False):
        self.name, self.german, self.english = name, german, english
        self.colour, self.area, self.beside = colour, area, beside


class Motif:
    def __init__(self, name, category, german, english, words_de, words_en, layers, tile):
        self.name, self.category, self.german, self.english = name, category, german, english
        self.words_de = [w.strip() for w in words_de.split(",")]
        self.words_en = [w.strip() for w in words_en.split(",")]
        self.layers, self.tile = layers, tile
        for i, upper in enumerate(layers):
            if upper.beside:  # lies next to the others: they make room for it
                for lower in layers[:i]:
                    lower.area = lower.area - upper.area
        if tile:
            frame = Area([[(complex(*a), complex(*a), complex(*b), complex(*b)) for a, b in (
                ((0, 0), (tile[0], 0)), ((tile[0], 0), tile), (tile, (0, tile[1])), ((0, tile[1]), (0, 0)))]])
            for one in layers:
                one.area = combine([frame, one.area], all)
            self.box = (0, 0, tile[0], tile[1])
        else:
            boxes = [one.area.box() for one in layers]
            self.box = (min(b[0] for b in boxes), min(b[1] for b in boxes),
                        max(b[2] for b in boxes), max(b[3] for b in boxes))
        self._part()
        self.smallest = SMALLEST.get(name, 30)  # 30 until it was measured

    def _part(self):
        """Each piece of a layer lies wholly on a lower one or wholly beside it. Where it would cross
        the edge of a lower one, that one makes room: the motif looks the same."""
        for i, upper in enumerate(self.layers):
            for piece in upper.area.pieces():
                for lower in self.layers[:i]:
                    if apart(piece.box(), lower.area.box()):
                        continue
                    left = amount(piece - lower.area)
                    if HAIR < left < amount(piece) - HAIR:
                        lower.area = lower.area - piece
        for one in self.layers:
            one.area = Area([loop for loop in one.area.loops if abs(loop_area(loop)) > HAIR])
            if not one.area.loops:
                raise ValueError("%s: nothing is left of the layer %s" % (self.name, one.name))

    @property
    def width(self):
        """The recommended width (mm)."""
        return max(5 * math.ceil(self.smallest * 1.5 / 5), 20)


def motif(name, category, german, english, words_de, words_en, *layers, tile=None):
    MOTIFS.append(Motif(name, category, german, english, words_de, words_en, list(layers), tile))


def number(value):
    text = "%.3f" % value
    text = text.rstrip("0").rstrip(".")
    return "0" if text == "-0" else text


def path_of(motif_, area):
    x0, _, x1, y1 = motif_.box
    k = motif_.width / (x1 - x0)

    def point(p):
        return "%s %s" % (number((p.real - x0) * k), number((y1 - p.imag) * k))
    words = []
    for loop in area.loops:
        words.append("M" + point(loop[0][0]))
        for n, s in enumerate(loop):
            if not is_line(s):
                words.append("C" + " ".join(point(p) for p in s[1:]))
            elif n < len(loop) - 1:
                words.append("L" + point(s[3]))
        words.append("Z")
    return "".join(words)


def svg_of(m):
    x0, y0, x1, y1 = m.box
    wide, high = number(m.width), number((y1 - y0) * m.width / (x1 - x0))
    lines = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%smm" height="%smm" viewBox="0 0 %s %s">'
        % (wide, high, wide, high),
        "<!-- SPDX-FileCopyrightText: %s -->" % AUTHOR,
        "<!-- SPDX-License-Identifier: %s -->" % LICENSE,
        "<title>%s</title>" % escape(m.english),
        "<metadata>",
        '<f:motif xmlns:f="%s" id=%s category=%s min-width="%s" author=%s source=%s license=%s>' % (
            NAMESPACE, quoteattr(m.name), quoteattr(m.category), number(m.smallest), quoteattr(AUTHOR),
            quoteattr(SOURCE), quoteattr(LICENSE)),
        "<f:name de=%s en=%s/>" % (quoteattr(m.german), quoteattr(m.english)),
        "<f:keywords de=%s en=%s/>" % (quoteattr(", ".join(m.words_de)), quoteattr(", ".join(m.words_en))),
    ]
    for one in m.layers:
        lines.append("<f:layer id=%s de=%s en=%s/>" % (
            quoteattr(one.name), quoteattr(one.german), quoteattr(one.english)))
    lines += ["</f:motif>", "</metadata>"]
    for one in m.layers:
        lines.append('<g id=%s fill="%s">' % (quoteattr(one.name), one.colour))
        lines.append('<path d="%s"/>' % path_of(m, one.area))
        lines.append("</g>")
    return "\n".join(lines + ["</svg>", ""])
