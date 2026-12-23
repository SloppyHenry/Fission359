# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Nature and flowers."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, leaf, line, petal, poly, rect,
                     ring, sector, stroke, sym)
from .model import (BLUE, BROWN, DARK, FIR, GOLD, GREEN, GREY, LIME, ORANGE, PINK, PURPLE, RED, SAND, SKY, TAN, WHITE,
                    YELLOW, Layer, motif)


def make(*given):
    motif(given[0], "nature", *given[1:])


make("daisy", "Gänseblümchen", "Daisy", "Margerite, Blume, Blüte, Wiese", "flower, marguerite, meadow",
     Layer("petals", "Blütenblätter", "Petals", WHITE, join(circle(0, 0, 25), around(petal(0, 8, 40, 20), 8))),
     Layer("centre", "Mitte", "Centre", YELLOW, circle(0, 0, 16), beside=True))
make("sunflower", "Sonnenblume", "Sunflower", "Blume, Sommer, Garten", "flower, summer, garden",
     Layer("stem", "Stängel", "Stem", GREEN, join(stroke("0,0 2,-24 0,-54", 5.5), leaf(1, -40, 26, 14, 58), leaf(1, -44, 26, 14, -58))),
     Layer("petals", "Blütenblätter", "Petals", YELLOW, join(circle(0, 0, 22), around(leaf(0, 15, 23, 15), 13)).move(0, 14), beside=True),
     Layer("centre", "Mitte", "Centre", BROWN, circle(0, 14, 18), beside=True),
     Layer("seeds", "Kerne", "Seeds", GOLD, join(circle(0, 14, 2.6), around(circle(0, 11, 2.4), 7).move(0, 14))))
make("tulip", "Tulpe", "Tulip", "Blume, Frühling, Holland", "flower, spring, garden",
     Layer("stem", "Stängel und Blätter", "Stem and leaves", GREEN, join(rect(-2.6, -50, 2.6, 6), blob("0,-50! 12,-38 24,-20 28,2! 14,-10 4,-28"), blob("0,-50! -12,-40 -22,-24 -24,-8! -12,-16 -4,-32"))),
     Layer("outer", "Blüte", "Blossom", RED, sym("0,34 8,38 20,50! 24,28 16,8 0,2"), beside=True),
     Layer("inner", "Inneres Blatt", "Inner petal", "#e76a6a", sym("0,48! 9,32 9,16 0,7")))
make("rose", "Rose", "Rose", "Blume, Liebe, Valentinstag", "flower, love, valentine",
     Layer("stem", "Stängel", "Stem", GREEN, join(stroke("0,4 2,-20 -2,-52", 5), leaf(1, -22, 25, 14, -58), leaf(0, -32, 25, 14, 58))),
     Layer("blossom", "Blüte", "Blossom", RED, sym("0,48 15,47 25,36 24,16 12,2 0,-1"), beside=True),
     Layer("folds", "Blütenfalten", "Folds", PINK, join(stroke("-2,30 5,32 6,24 -4,22 -11,29 -5,40 9,40 17,29", 3.6), stroke("-19,24 -14,12 -2,8", 3.6), stroke("17,18 13,11 7,8", 3.6))))
make("poppy", "Mohnblume", "Poppy", "Mohn, Klatschmohn, Blume, Feld", "flower, field, red",
     Layer("stem", "Stängel", "Stem", GREEN, join(stroke("0,6 4,-20 -2,-52", 4.4), stroke("2,-34 14,-24 22,-6", 4), ellipse(23, -2, 5, 8, -20))),
     Layer("petals", "Blütenblätter", "Petals", RED, blob("0,45 14,50 26,40 38,30 36,14 24,2 10,2 0,-3 -10,2 -24,2 -36,14 -38,30 -26,40 -14,50"), beside=True),
     Layer("centre", "Mitte", "Centre", DARK, join(circle(0, 22, 7), around(circle(0, 13, 2.4), 8, 0).move(0, 22))))
make("lavender", "Lavendel", "Lavender", "Provence, Kräuter, Duft", "herb, provence, scent",
     Layer("stems", "Stängel", "Stems", GREEN, join(rect(-1.9, -50, 1.9, 0), both(stroke("0,-46 12,-20 21,10", 3.6)))),
     Layer("flowers", "Blüten", "Flowers", PURPLE, join([ellipse(0, 46 - 8.4 * i, w, 5.4) for i, w in enumerate((4, 6.5, 8, 9, 8.6, 7))],
                                                   [join([ellipse(0, 25 - 7.4 * i, w, 4.8) for i, w in enumerate((3.6, 5.4, 6.6, 6))]).turn(-17 * s).move(s * 18, 8) for s in (-1, 1)]), beside=True))
make("lotus", "Seerose", "Water lily", "Lotus, Teich, Blüte, Yoga", "lotus, pond, blossom, yoga",
     Layer("outer", "Äußere Blätter", "Outer petals", PINK, both(join(leaf(2, -20, 50, 22, -72), leaf(1, -20, 54, 24, -44)))),
     Layer("inner", "Innere Blätter", "Inner petals", "#d97a9b", join(both(leaf(1, -22, 54, 21, -21))), beside=True),
     Layer("front", "Vorderes Blatt", "Front petal", PINK, leaf(0, -22, 56, 24), beside=True),
     Layer("pad", "Seerosenblatt", "Lily pad", GREEN, ellipse(0, -26, 44, 8), beside=True))
make("maple-leaf", "Ahornblatt", "Maple leaf", "Herbst, Blatt, Laub", "autumn, fall, foliage",
     Layer("leaf", "Blatt", "Leaf", ORANGE, join(poly([(x, y) for x, y in (
         (0, 50), (8, 33), (17, 38), (14, 12), (26, 25), (29, 17), (45, 19), (40, 6), (47, 1), (24, -17), (27, -27), (3, -23),
         (-3, -23), (-27, -27), (-24, -17), (-47, 1), (-40, 6), (-45, 19), (-29, 17), (-26, 25), (-14, 12), (-17, 38), (-8, 33))], 1), rect(-2.4, -50, 2.4, -20, 1))),
     Layer("veins", "Blattadern", "Veins", "#c9601f", join(line([(0, -22), (0, 30)], 3.4), both(line([(0, -16), (32, 9)], 3.4)))))
make("oak-leaf", "Eichenblatt mit Eichel", "Oak leaf with acorn", "Eiche, Eichel, Herbst, Laub", "oak, acorn, autumn, foliage",
     Layer("leaf", "Blatt", "Leaf", GREEN, sym("0,48 9,42 9,32! 20,30 19,18! 27,12 24,0! 25,-8 16,-16! 14,-24 3,-29! 3,-44! 0,-44").turn(24).move(-10, 0)),
     Layer("vein", "Blattader", "Vein", LIME, line([(0, -24), (0, 30)], 3.6).turn(24).move(-10, 0)),
     Layer("nut", "Eichel", "Acorn", TAN, sym("0,-2 13,-2! 12,-18 4,-29 0,-34!").move(35, -10), beside=True),
     Layer("cap", "Hütchen", "Cap", BROWN, join(blob("-15,-3 -12,6 0,10 12,6 15,-3 0,-4"), rect(-2, 8, 2, 17, 1)).move(35, -10), beside=True))
make("clover", "Glücksklee", "Four-leaf clover", "Kleeblatt, Glück, Silvester", "lucky, shamrock, good luck",
     Layer("stem", "Stängel", "Stem", FIR, stroke("1,-8 4,-24 18,-46", [9, 6, 5])),
     Layer("leaves", "Blätter", "Leaves", GREEN, join(around(heart(0, 22, 38), 4, 45), circle(0, 0, 6)).move(0, 6), beside=True),
     Layer("veins", "Blattadern", "Veins", LIME, around(line([(0, 9), (0, 25)], 3.6), 4, 45).move(0, 6)))
make("mushroom", "Fliegenpilz", "Toadstool", "Pilz, Glückspilz, Wald", "mushroom, fly agaric, forest",
     Layer("stem", "Stiel", "Stem", WHITE, sym("0,8 9,6 10,-20 16,-40 0,-44")),
     Layer("skirt", "Ring", "Skirt", SAND, sym("0,6 12,5! 16,-9! 0,-12"), beside=True),
     Layer("cap", "Hut", "Cap", RED, sym("0,46 26,36 42,14 40,3 0,-1"), beside=True),
     Layer("dots", "Punkte", "Dots", WHITE, join(circle(0, 32, 6), circle(-20, 21, 5.4), circle(21, 21, 5.4), circle(3, 13, 4.6), circle(-30, 9, 3.4), circle(31, 9, 3.4), circle(-12, 7, 3))))
make("cactus", "Kaktus", "Cactus", "Topfpflanze, Wüste, Sukkulente", "plant, desert, succulent",
     Layer("cactus", "Kaktus", "Cactus", GREEN, join(line([(0, -20), (0, 32)], 22), line([(0, -6), (27, -6), (27, 14)], 11), line([(0, 4), (-26, 4), (-26, 22)], 11))),
     Layer("spines", "Stacheln", "Spines", WHITE, join([line([(x, y), (x, y + 5)], 3) for x, y in ((0, 22), (4, 14), (-4, 6), (4, -4), (-26, 14), (27, 6))])),
     Layer("flower", "Blüte", "Flower", PINK, around(petal(0, 0, 11, 8), 5).move(0, 45), beside=True),
     Layer("pot", "Topf", "Pot", ORANGE, join(poly([(-19, -20), (19, -20), (14, -50), (-14, -50)], 2), rect(-23, -26, 23, -16, 2)), beside=True))
make("tree", "Laubbaum", "Tree", "Baum, Garten, Sommer, Natur", "garden, summer, nature",
     Layer("trunk", "Stamm", "Trunk", BROWN, blob("-5,4! 5,4! 6,-24 13,-48! -13,-48! -6,-24")),
     Layer("crown", "Krone", "Crown", GREEN, join(circle(0, 26, 22), circle(-22, 12, 18), circle(22, 12, 18), circle(-9, -2, 14), circle(10, -2, 14)), beside=True),
     Layer("apples", "Äpfel", "Apples", RED, join([circle(x, y, 3.8) for x, y in ((-24, 14), (-6, 32), (13, 24), (25, 7), (0, 8), (-12, -2))])))
make("palm", "Palme", "Palm tree", "Strand, Insel, Urlaub, Südsee", "beach, island, holiday, tropical",
     Layer("trunk", "Stamm", "Trunk", BROWN, stroke("3,18 -2,-6 -8,-40", [5.5, 7, 9])),
     Layer("leaves", "Blätter", "Leaves", GREEN, join([blob("0,-3! 16,9 32,6 43,-7! 28,-2 14,-1").turn(t).move(3, 20) for t in (0, 48)],
                                                 [blob("0,-3! 16,9 32,6 43,-7! 28,-2 14,-1").flip().turn(-t).move(3, 20) for t in (0, 48)],
                                                 [blob("0,3! 14,2 25,-8 28,-24! 18,-14 8,-8").move(3, 18), blob("0,3! 14,2 25,-8 28,-24! 18,-14 8,-8").flip().move(3, 18), circle(3, 20, 8)])),
     Layer("nuts", "Kokosnüsse", "Coconuts", TAN, join(circle(-4.6, 10.5, 4.6), circle(10, 10.5, 4.6)), beside=True),
     Layer("sand", "Insel", "Island", YELLOW, blob("-42,-44 -26,-38 -8,-35 14,-38 38,-44 20,-48 -20,-48"), beside=True))
make("fern", "Farnblatt", "Fern", "Farn, Zweig, Blatt, Wald", "branch, leaf, forest, frond",
     Layer("fern", "Farn", "Fern", GREEN, join(stroke("0,-52 1,-10 0,46", [5, 4, 3.4]), [leaf(0, y, n, 0.27 * n + 2, s * 58) for s in (-1, 1) for y, n in (
         (-34, 34), (-20, 32), (-6, 28), (8, 23), (21, 18), (32, 13))], leaf(0, 38, 14, 7))))
make("monstera", "Monstera-Blatt", "Monstera leaf", "Dschungel, tropisch, Zimmerpflanze", "jungle, tropical, houseplant",
     Layer("leaf", "Blatt", "Leaf", FIR, join(sym("0,-30! 10,-38 28,-30 40,-6 34,22 16,42 0,50!") - both(join(
         [blob([(50, 0, 1), (19, 5.0, 0), (13, 0, 0), (19, -5.0, 0)]).turn(t, 0, y - 2).move(0, y) for t, y in ((-22, -14), (4, 0), (26, 12))])),
         rect(-2.4, -54, 2.4, -26, 1))),
     Layer("vein", "Blattader", "Vein", LIME, line([(0, -28), (0, 36)], 3.6)))
make("apple", "Apfel", "Apple", "Obst, Ernte, Schule, Lehrer", "fruit, harvest, school, teacher",
     Layer("stem", "Stiel", "Stem", BROWN, stroke("0,22 1,34 7,44", 5)),
     Layer("leaf", "Blatt", "Leaf", GREEN, leaf(5, 30, 26, 14, -62)),
     Layer("apple", "Apfel", "Apple", RED, sym("0,22 14,29 34,20 37,-6 24,-36 10,-42 0,-38"), beside=True),
     Layer("shine", "Glanz", "Shine", WHITE, stroke("-27,0 -26,10 -19,17", 4.4)))
make("cherries", "Kirschen", "Cherries", "Obst, Sommer, Kirsche", "fruit, summer, red",
     Layer("stems", "Stiele", "Stems", GREEN, join(stroke("8,40 -10,20 -20,-4", 4), stroke("8,40 14,16 20,-8", 4), blob("8,40! 22,46 38,36! 26,28"))),
     Layer("cherries", "Kirschen", "Cherries", RED, join(circle(-21, -20, 19), circle(21, -26, 19)), beside=True),
     Layer("shine", "Glanz", "Shine", WHITE, join(arc_line(-21, -20, 11.5, 110, 170, 4), arc_line(21, -26, 11.5, 110, 170, 4))))
make("strawberry", "Erdbeere", "Strawberry", "Obst, Beere, Sommer, Marmelade", "fruit, berry, summer, jam",
     Layer("berry", "Erdbeere", "Berry", RED, sym("0,24 20,27 35,12 26,-18 10,-42 0,-46")),
     Layer("leaves", "Blätter", "Leaves", GREEN, join([leaf(0, 26, 25, 12, t) for t in (90, 130, 180, 230, 270)], stroke("0,24 1,36 7,44", 4.6)), beside=True),
     Layer("seeds", "Kerne", "Seeds", YELLOW, join([ellipse(x, y, 1.9, 2.8) for x, y in ((-20, 3), (-8, -5), (8, -5), (20, 3), (-15, -16), (0, -18), (15, -16), (-6, -31), (6, -31))])))
make("pear", "Birne", "Pear", "Obst, Ernte, Herbst", "fruit, harvest, autumn",
     Layer("stem", "Stiel", "Stem", BROWN, stroke("0,30 2,42 8,50", 4.6)),
     Layer("leaf", "Blatt", "Leaf", GREEN, leaf(3, 38, 26, 13, -76)),
     Layer("pear", "Birne", "Pear", LIME, sym("0,36 11,31 14,14 26,-6 30,-26 18,-44 0,-47"), beside=True),
     Layer("shine", "Glanz", "Shine", WHITE, stroke("-20,-28 -19,-16 -13,-6", 4.2)))
make("pumpkin", "Kürbis", "Pumpkin", "Herbst, Halloween, Erntedank", "autumn, halloween, thanksgiving",
     Layer("stem", "Stiel", "Stem", GREEN, blob("-6,15! 7,15! 6,34 14,43! 5,46! -3,38")),
     Layer("sides", "Kürbis", "Pumpkin", ORANGE, join(both(ellipse(28, -6, 20, 30)), both(ellipse(15, -6, 18, 33)), ellipse(0, -6, 14, 28)), beside=True),
     Layer("ribs", "Rippen", "Ribs", "#c9601f", both(join(stroke("10,20 15,-6 10,-32", 3.4), stroke("26,18 33,-6 26,-30", 3.4)))),)
