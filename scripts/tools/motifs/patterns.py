# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Patterns: tiles that join on all sides. The tile is from 0, 0 to its size; what sticks out on one
side comes in again on the other."""

import math

from .curves import (Area, around, arc_line, both, circle, drop, ellipse, heart, join, leaf, line, petal, poly, rect,
                     regular, ring, sector, star, stroke, sym)
from .model import (BLUE, BROWN, DARK, FIR, GOLD, GREEN, GREY, NAVY, ORANGE, PINK, PURPLE, RED, SAND, SKY, TAN, WHITE,
                    YELLOW, Layer, motif)


def make(name, german, english, words_de, words_en, size, *layers):
    motif("pattern-" + name, "patterns", german, english, "Muster, Kachel, " + words_de, "tile, seamless, " + words_en, *layers, tile=size)


def again(area, w, h):
    """The area and its copies in the eight tiles around, as far as they reach into the tile."""
    x0, y0, x1, y1 = area.box()
    found = [area.move(i * w, k * h) for i in (-1, 0, 1) for k in (-1, 0, 1)
             if x1 + i * w > 0 and x0 + i * w < w and y1 + k * h > 0 and y0 + k * h < h]
    return found


def spread(w, h, *areas):
    return join([again(a, w, h) for a in areas])


W = 40.0
make("dots", "Punkte", "Dots", "gepunktet, Tupfen", "polka dots, spotted", (W, W),
     Layer("ground", "Grund", "Ground", RED, rect(0, 0, W, W)),
     Layer("dots", "Punkte", "Dots", WHITE, join(circle(10, 10, 5.5), circle(30, 30, 5.5))))
make("stars", "Sternenhimmel", "Starry sky", "Sterne, Nacht, Weihnachten", "stars, night, christmas", (50.0, 50.0),
     Layer("ground", "Grund", "Ground", NAVY, rect(0, 0, 50, 50)),
     Layer("stars", "Sterne", "Stars", YELLOW, join(star(12, 13, 5, 8, 3.8, tip=0.6), star(36, 33, 5, 9.5, 4.6, 70, tip=0.6), star(34, 9, 5, 5, 2.6, 80, tip=0.4), star(11, 37, 5, 5.6, 2.8, 100, tip=0.4))))
hexagon = 40 / math.sqrt(3)
make("honeycomb", "Bienenwaben", "Honeycomb", "Waben, Sechseck, Bienen", "hexagon, bees, comb", (W, hexagon * 3),
     Layer("wax", "Waben", "Wax", GOLD, rect(0, 0, W, hexagon * 3)),
     Layer("honey", "Honig", "Honey", YELLOW, spread(W, hexagon * 3, regular(20, hexagon, 6, hexagon - 3.4, 90, 1.5), regular(0, hexagon * 2.5, 6, hexagon - 3.4, 90, 1.5))))

def scales():
    """Rows of scales, each before the one above it."""
    found = Area()
    for row in range(4, -3, -1):
        spots = [(x, 10 * row + 5) for x in ((0, 40) if row % 2 else (-20, 20, 60))]
        found = found - join([circle(x, y, 20) for x, y in spots])
        found = found | join([[ring(x, y, 20, 16), ring(x, y, 11.5, 7.5)] for x, y in spots])
    return found


make("scales", "Schuppen", "Scales", "Fischschuppen, Wellen, japanisch, Meerjungfrau", "fish scales, waves, seigaiha, mermaid", (W, 20.0),
     Layer("ground", "Grund", "Ground", WHITE, rect(0, 0, W, 20)),
     Layer("arcs", "Bögen", "Arcs", BLUE, scales()))
make("chevron", "Zickzack", "Chevron", "Winkel, Streifen, gestreift", "zigzag, stripes", (W, 20.0),
     Layer("ground", "Grund", "Ground", WHITE, rect(0, 0, W, 20)),
     Layer("zigzag", "Zickzack", "Zigzag", PURPLE, join([poly([(-20, y - 20), (0, y), (20, y - 20), (40, y), (60, y - 20), (60, y - 10), (40, y + 10), (20, y - 10), (0, y + 10), (-20, y - 10)]) for y in (5, 25)])))
make("waves", "Wellen", "Waves", "Meer, Wasser, maritim", "sea, water, nautical", (W, 20.0),
     Layer("ground", "Grund", "Ground", SKY, rect(0, 0, W, 20)),
     Layer("waves", "Wellen", "Waves", BLUE, stroke([(x, 10 + (4 if i % 2 else -4)) for i, x in enumerate(range(-40, 81, 20))], 7)))
make("checks", "Karo", "Checks", "Schachbrett, kariert, Zielflagge", "chequered, chessboard, gingham", (W, W),
     Layer("ground", "Grund", "Ground", WHITE, rect(0, 0, W, W)),
     Layer("across", "Querstreifen", "Across", PINK, rect(0, 10, W, 30)),
     Layer("down", "Längsstreifen", "Down", PINK, join(rect(10, 0, 30, 10), rect(10, 30, 30, 40))),
     Layer("crossing", "Kreuzung", "Crossing", RED, rect(10, 10, 30, 30)))
make("hearts", "Herzchen", "Hearts", "Herzen, Liebe, Valentinstag", "love, valentine", (W, W),
     Layer("ground", "Grund", "Ground", WHITE, rect(0, 0, W, W)),
     Layer("red", "Rote Herzen", "Red hearts", RED, heart(10.5, 10, 15)),
     Layer("pink", "Rosa Herzen", "Pink hearts", PINK, heart(30, 30, 15)))
make("basket", "Flechtwerk", "Basket weave", "Korb, geflochten, Parkett", "woven, wicker, parquet", (W, W),
     Layer("ground", "Grund", "Ground", BROWN, rect(0, 0, W, W)),
     Layer("across", "Quer", "Across", TAN, join([rect(x + 1.6, y + d, x + 18.4, y + d + 7) for x, y in ((0, 0), (20, 20)) for d in (1.7, 11.3)])),
     Layer("down", "Längs", "Down", SAND, join([rect(x + d, y + 1.6, x + d + 7, y + 18.4) for x, y in ((20, 0), (0, 20)) for d in (1.7, 11.3)])))
make("quatrefoil", "Marokkanisch", "Moroccan", "Vierpass, Orient, Fliese, Gitter", "quatrefoil, lattice, oriental", (W, W),
     Layer("lattice", "Gitter", "Lattice", GOLD, rect(0, 0, W, W)),
     Layer("fields", "Felder", "Fields", NAVY, spread(W, W, *[join(rect(x - 7, y - 7, x + 7, y + 7), circle(x, y + 8, 8.4), circle(x, y - 8, 8.4), circle(x + 8, y, 8.4), circle(x - 8, y, 8.4)) for x, y in ((20, 20),)],
                                                       star(0, 0, 4, 12, 5.4))))
make("leaves", "Blätterranken", "Leaf vines", "Blätter, Ranke, Natur", "vine, nature, foliage", (30.0, W),
     Layer("ground", "Grund", "Ground", WHITE, rect(0, 0, 30, W)),
     Layer("leaves", "Blätter", "Leaves", GREEN, spread(30, W, join(rect(13.2, -10, 16.8, 50)), *[leaf(15, y, 16, 8.6, s * 48) for y, s in ((2, 1), (2, -1), (22, 1), (22, -1))])))
make("flowers", "Blümchen", "Little flowers", "Blumen, Streublumen, Frühling", "floral, ditsy, spring", (W, W),
     Layer("ground", "Grund", "Ground", SKY, rect(0, 0, W, W)),
     Layer("petals", "Blüten", "Petals", WHITE, join(*[around(circle(0, 5, 4.2), 5).move(x, y) for x, y in ((10.5, 10), (30, 30))])),
     Layer("centres", "Mitten", "Centres", YELLOW, join(circle(10.5, 10, 3), circle(30, 30, 3))),
     Layer("dots", "Punkte", "Dots", PINK, join(circle(30, 9, 2.6), circle(10, 30, 2.6))))
make("snow", "Schneefall", "Snowfall", "Schneeflocken, Winter, Weihnachten", "snowflakes, winter, christmas", (W, W),
     Layer("ground", "Grund", "Ground", BLUE, rect(0, 0, W, W)),
     Layer("flakes", "Flocken", "Flakes", WHITE, join(around(join(line([(0, 0), (0, 9)], 2.6), circle(0, 9, 2)), 6).move(12, 12), around(line([(0, 0), (0, 7)], 2.6), 6, 30).move(31, 30),
                                                 circle(31, 11, 2.4), circle(12, 31, 2.4), circle(3, 24, 1.7))))
make("greek-key", "Mäander", "Greek key", "Griechisch, Bordüre, antik", "meander, border, ancient", (W, 36.0),
     Layer("ground", "Grund", "Ground", WHITE, rect(0, 0, W, 36)),
     Layer("key", "Mäander", "Key", BLUE, join(rect(0, 3, W, 8), rect(2, 3, 7, 33), rect(2, 28, 33, 33), rect(28, 13, 33, 33), rect(12, 13, 33, 18), rect(12, 13, 17, 23))))
