# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Ornaments and frames."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, leaf, line, petal, poly, rect,
                     regular, ring, sector, star, stroke, sym)
from .model import (BLUE, BROWN, DARK, GOLD, GREEN, NAVY, ORANGE, PINK, PURPLE, RED, SAND, SKY, WHITE, YELLOW, Layer, motif)


def make(*given):
    motif(given[0], "ornaments", *given[1:])


make("laurel", "Lorbeerkranz", "Laurel wreath", "Sieger, Ehrung, Kranz, Jubiläum", "winner, award, honour, anniversary",
     Layer("laurel", "Lorbeer", "Laurel", GOLD, both(join(
         arc_line(0, 0, 38, -90, 62, 4), [leaf(0, 0, 17, 8.6, -28).move(39, 0).turn(a) for a in range(-66, 58, 24)],
         [leaf(0, 0, 14, 7.6, 34).move(36.5, 0).turn(a) for a in range(-54, 58, 24)], leaf(0, 0, 14, 8).move(38, 0).turn(61)))))
make("leaf-frame", "Blätterrahmen", "Leaf frame", "Rahmen, Kranz, Blumen, Namensschild", "wreath, flowers, name tag, circle",
     Layer("leaves", "Blätter", "Leaves", GREEN, join(ring(0, 0, 39, 35), [join(leaf(37, 0, 15, 8.4, 28), leaf(37, 0, 15, 8.4, -62).turn(8)).turn(a) for a in (
         72, 97, 122, 147, 172, 197, 276, 301, 326, 351)])),
     Layer("flowers", "Blüten", "Flowers", PINK, join([around(circle(0, 4.6, 4.4), 5).move(37, 0).turn(a) for a in (16, 50, 222, 256)]), beside=True),
     Layer("centres", "Blütenmitten", "Flower centres", YELLOW, join([circle(37, 0, 3).turn(a) for a in (16, 50, 222, 256)])))
make("scalloped-frame", "Wellenrahmen", "Scalloped frame", "Rahmen, rund, Etikett, Untersetzer", "round, label, coaster, doily",
     Layer("frame", "Rahmen", "Frame", BLUE, join(circle(0, 0, 42), around(circle(41.5, 0, 6.4), 20)) - circle(0, 0, 33)),
     Layer("dots", "Punkte", "Dots", WHITE, around(circle(41, 0, 2.6), 20)))
make("oval-frame", "Ovaler Rahmen", "Oval frame", "Rahmen, Medaillon, Porträt, Schleife", "medallion, portrait, cameo, bow",
     Layer("frame", "Rahmen", "Frame", GOLD, ellipse(0, -4, 34, 43) - ellipse(0, -4, 27, 36)),
     Layer("bow", "Schleife", "Bow", RED, join(both(blob("2,39! 9,48 20,50 22,40 18,31 9,34")), circle(0, 39, 5.4)), beside=True),
     Layer("pearls", "Perlen", "Pearls", WHITE, join([circle(30.5 * c, -4 + 39.5 * s, 2) for c, s in (
         (1, 0), (-1, 0), (0, -1), (.866, .5), (-.866, .5), (.866, -.5), (-.866, -.5), (.5, -.866), (-.5, -.866))])))
make("deco-frame", "Art-déco-Rahmen", "Art deco frame", "Rahmen, Zwanziger, Einladung, Schild", "twenties, invitation, sign, gatsby",
     Layer("outer", "Äußerer Rahmen", "Outer frame", GOLD, poly([(-50, -24), (-40, -24), (-40, -34), (40, -34), (40, -24), (50, -24), (50, 24), (40, 24), (40, 34), (-40, 34), (-40, 24), (-50, 24)], 0.6)
           - poly([(-46, -20), (-36, -20), (-36, -30), (36, -30), (36, -20), (46, -20), (46, 20), (36, 20), (36, 30), (-36, 30), (-36, 20), (-46, 20)], 0.4)),
     Layer("inner", "Innerer Rahmen", "Inner frame", NAVY, poly([(-42, -16), (-32, -16), (-32, -26), (32, -26), (32, -16), (42, -16), (42, 16), (32, 16), (32, 26), (-32, 26), (-32, 16), (-42, 16)], 0.4)
           - poly([(-38, -12), (-28, -12), (-28, -22), (28, -22), (28, -12), (38, -12), (38, 12), (28, 12), (28, 22), (-28, 22), (-28, 12), (-38, 12)], 0.4)),
     Layer("fans", "Fächer", "Fans", GOLD, both(join(sector(39.5, 23.5, 9.5, 0, 0, 90), sector(39.5, -23.5, 9.5, 0, 270, 360)))))
make("mandala", "Mandala", "Mandala", "Blüte, Yoga, Meditation, Kreis", "flower, yoga, meditation, circle",
     Layer("outer", "Äußere Blätter", "Outer petals", BLUE, join(circle(0, 0, 32), around(leaf(0, 25, 24, 20), 12))),
     Layer("middle", "Mittlere Blätter", "Middle petals", SKY, join(circle(0, 0, 23), around(leaf(0, 15, 23, 14), 8, 22.5))),
     Layer("inner", "Innere Blätter", "Inner petals", YELLOW, join(circle(0, 0, 10), around(leaf(0, 4, 21, 11), 8))),
     Layer("dots", "Punkte", "Dots", WHITE, around(circle(0, 37, 2.8), 12)),
     Layer("centre", "Mitte", "Centre", RED, circle(0, 0, 6)))
make("rosette", "Rosette", "Rosette", "Kirchenfenster, Blüte, gotisch, Maßwerk", "church window, gothic, tracery, flower",
     Layer("rosette", "Rosette", "Rosette", PURPLE, circle(0, 0, 48) - join(around(ellipse(0, 28, 9, 13), 8), around(circle(0, 38, 3.4), 8, 22.5), circle(0, 0, 8))))
half = join(stroke("0,-6 10,-2 22,6 34,4 38,-6 30,-12 23,-6 27,-1", [6, 6, 5, 4.6, 4, 3.8, 3.6]), leaf(12, -2, 17, 8, -10), leaf(33, 4, 17, 8, -44), leaf(16, 2, 13, 7, -150))
make("scroll-divider", "Schnörkel", "Flourish", "Trenner, Ornament, Zierleiste, Einladung", "divider, scroll, ornament, invitation",
     Layer("scrolls", "Schnörkel", "Scrolls", DARK, both(half)), Layer("heart", "Herz", "Heart", RED, heart(0, 7, 17), beside=True))
make("corner", "Eckornament", "Corner ornament", "Ecke, Ranke, Blätter, Karte", "vine, leaves, card, edge",
     Layer("vine", "Ranke", "Vine", GREEN, join(stroke("-36,-36 -40,0 -44,44", 4.4), stroke("-36,-36 0,-40 44,-44", 4.4), stroke("-40,-10 -26,-6 -20,8 -30,14 -34,6", [4.4, 4, 3.6]),
                                              stroke("-10,-40 -6,-26 8,-20 14,-30 6,-34", [4.4, 4, 3.6]), [leaf(x, y, 15, 8, t) for x, y, t in (
                                                  (-41, 20, -50), (-43, 30, 40), (20, -41, -40), (30, -43, -130), (-42, 40, -10), (40, -42, -80))])),
     Layer("flower", "Blüte", "Flower", RED, around(circle(0, 6, 6), 5).move(-34, -34), beside=True),
     Layer("centre", "Blütenmitte", "Flower centre", YELLOW, circle(-34, -34, 4)))
make("banner", "Schriftband", "Ribbon banner", "Banner, Schleife, Name, Titel", "ribbon, name, title, scroll",
     Layer("ends", "Enden", "Ends", "#a3222d", both(poly([(26, 2), (50, 2), (42, -9), (50, -20), (26, -20)], 0.8))),
     Layer("band", "Band", "Band", RED, blob("-36,12! 0,17 36,12! 36,-12! 0,-7 -36,-12!"), beside=True),
     Layer("lines", "Zierlinien", "Lines", WHITE, stroke("-31,8.4 0,12.4 31,8.4", 3)))
make("label", "Etikett", "Label", "Schild, Name, Plakette, Rahmen", "name plate, tag, plaque, frame",
     Layer("plate", "Schild", "Plate", SAND, rect(-50, -28, 50, 28) - join([circle(x, y, 12) for x in (-50, 50) for y in (-28, 28)])),
     Layer("line", "Linie", "Line", BROWN, (rect(-45, -23, 45, 23) - join([circle(x, y, 12) for x in (-45, 45) for y in (-23, 23)]))
           - (rect(-41, -19, 41, 19) - join([circle(x, y, 12) for x in (-41, 41) for y in (-19, 19)]))),
     Layer("stars", "Sterne", "Stars", GOLD, both(circle(33, 0, 3.4))))
make("celtic-knot", "Keltischer Knoten", "Celtic knot", "Dreifaltigkeit, Irland, Triquetra", "trinity, ireland, triquetra",
     Layer("knot", "Knoten", "Knot", GREEN, around(
         ring(0, 18.5, 32, 26.6) & (circle(-16, -9.25, 32) | circle(16, -9.25, 32)), 3)))
make("heart-frame", "Herzrahmen", "Heart frame", "Rahmen, Herz, Foto, Liebe", "photo, love, border",
     Layer("frame", "Rahmen", "Frame", PINK, heart(0, 0, 100) - heart(0, -1.5, 74)),
     Layer("hearts", "Kleine Herzen", "Small hearts", RED, join(heart(29, -31, 15).turn(8, 29, -31), heart(16, -44, 11).turn(-6, 16, -44)), beside=True))
