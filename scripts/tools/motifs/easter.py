# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Easter."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, join, leaf, line, petal, poly, rect, sector,
                     stroke, sym)
from .model import (BLUE, BROWN, DARK, GOLD, GREEN, GREY, LIME, ORANGE, PINK, PURPLE, RED, SAND, SKY, TAN, WHITE, YELLOW,
                    Layer, motif)


def make(*given):
    motif(given[0], "easter", *given[1:])


EGG = sym("0,50 20,36 33,8 34,-10 24,-34 0,-44")
WORDS = ("Osterei, Ei, bemalt", "easter egg, painted, pysanka")

make("egg-stripes", "Osterei mit Streifen", "Striped egg", *WORDS,
     Layer("egg", "Ei", "Egg", PINK, EGG),
     Layer("bands", "Streifen", "Bands", PURPLE, join(rect(-50, 17, 50, 24), rect(-50, -27, 50, -20)) & EGG),
     Layer("zigzag", "Zickzack", "Zigzag", WHITE, line([(x, 5 if i % 2 else -5) for i, x in enumerate(range(-50, 51, 10))], 5) & EGG),
     Layer("dots", "Punkte", "Dots", YELLOW, join(circle(0, 34, 3.4), circle(-9, 32, 2.8), circle(9, 32, 2.8),
                                             circle(0, -34.5, 3), circle(-10, -33, 2.6), circle(10, -33, 2.6))))
make("egg-flowers", "Osterei mit Blumen", "Egg with flowers", *WORDS,
     Layer("egg", "Ei", "Egg", SKY, EGG),
     Layer("petals", "Blüten", "Petals", WHITE, join([around(circle(0, 5.4, 4.6), 5).scale(k).turn(t).move(x, y) for x, y, k, t in (
         (-11, 13, 1.2, 0), (13, -7, 1.3, 20), (-12, -20, 1.05, 40), (7, 32, 0.85, 10))])),
     Layer("centres", "Blütenmitten", "Flower centres", YELLOW, join(circle(-11, 13, 4), circle(13, -7, 4.2), circle(-12, -20, 3.5), circle(7, 32, 3))))
make("egg-folk", "Osterei mit Tulpe", "Egg with tulip", *WORDS,
     Layer("egg", "Ei", "Egg", RED, EGG),
     Layer("stem", "Stängel", "Stem", LIME, join(rect(-2, -30, 2, 4), both(leaf(1, -26, 26, 10, -42)))),
     Layer("tulip", "Tulpe", "Tulip", YELLOW, sym("0,30! 5,20 14,27! 14,10 8,2 0,0"), beside=True),
     Layer("dots", "Punkte", "Dots", WHITE, join([circle(s * x, y, 2.8) for s in (-1, 1) for x, y in ((23, 6), (24, -5), (12, -33))])))

make("bunny-sitting", "Osterhase", "Easter bunny", "Hase, Kaninchen, sitzend", "rabbit, hare, sitting",
     Layer("bunny", "Hase", "Bunny", TAN, blob(
         "18,50 24,38 21,22! 30,16 36,6 32,-3 22,-6! 24,-18 24,-30! 31,-33 33,-42! -28,-42! -36,-32 -36,-16 -26,-1 -8,3 2,2! 4,14 12,21! 10,36")),
     Layer("ear", "Ohr", "Ear", BROWN, stroke("16.5,42 17.5,34 17,26", [3, 4.4, 3])),
     Layer("tail", "Blume", "Tail", WHITE, circle(-37, -32, 8.5), beside=True),
     Layer("eye", "Auge", "Eye", DARK, circle(23, 10, 2.6)),
     Layer("leg", "Hinterlauf", "Hind leg", BROWN, stroke("-24,-33 -20,-16 -4,-14 4,-26 0,-35", 3.6)))

make("bunny-face", "Hasengesicht", "Bunny face", "Osterhase, Kaninchen, Ohren", "easter bunny, rabbit, ears",
     Layer("ears", "Ohren", "Ears", WHITE, both(sym("0,28 9,20 10,0 7,-26! 0,-26").turn(-9).move(14, 24))),
     Layer("inner", "Ohren innen", "Inner ears", PINK, both(sym("0,20 4,13 4,-4 0,-9").turn(-9).move(14, 24))),
     Layer("head", "Kopf", "Head", WHITE, sym("0,8 20,5 31,-12 25,-34 0,-42"), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, both(ellipse(12, -11, 3, 4))),
     Layer("nose", "Nase", "Nose", PINK, sym("0,-17 5.5,-18 0,-25!")),
     Layer("mouth", "Mund", "Mouth", GREY, both(arc_line(4.4, -26.5, 4.4, 180, 335, 3))))

make("bunny-in-egg", "Hase im Ei", "Bunny in an egg", "Osterhase, Ei, Schale", "easter bunny, egg, shell",
     Layer("ears", "Ohren", "Ears", TAN, both(sym("0,18 6.4,10 6,-14! 0,-14").turn(-8).move(11, 31))),
     Layer("inner", "Ohren innen", "Inner ears", PINK, both(sym("0,12 2.8,7 2.6,-1 0,-4").turn(-8).move(11, 31))),
     Layer("head", "Kopf", "Head", TAN, join(circle(0, 6, 21), rect(-19, -14, 19, 4)), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, both(circle(8, 9, 2.7))),
     Layer("nose", "Nase", "Nose", PINK, sym("0,3 4,2 0,-3!")),
     Layer("shell", "Schale", "Shell", BLUE, blob("-33,-6! -24,-13! -15,-5! -7,-13! 1,-5! 9,-13! 17,-5! 25,-13! 33,-6! 32,-26 20,-44 0,-50 -20,-44 -32,-26"), beside=True),
     Layer("dots", "Punkte", "Dots", WHITE, join(circle(-17, -25, 3.6), circle(0, -27, 3.6), circle(17, -25, 3.6), circle(-9, -38, 3.2), circle(9, -38, 3.2))))

make("chick", "Küken", "Chick", "Huhn, Vogel, gelb", "chicken, bird, baby",
     Layer("legs", "Beine", "Legs", ORANGE, both(join(line([(9, -28), (9, -44)], 4), line([(2, -46), (9, -42), (17, -46)], 4)))),
     Layer("body", "Körper", "Body", YELLOW, blob("0,42 20,34 27,18 28,4 32,-14 20,-30 0,-34 -20,-30 -32,-14 -28,4 -27,18 -20,34"), beside=True),
     Layer("tuft", "Schopf", "Tuft", YELLOW, join(stroke("0,40 -1,47 -7,50", [6, 3.6]), stroke("0,40 3,46 8,48", [6, 3.6]))),
     Layer("wings", "Flügel", "Wings", GOLD, both(blob("33,2! 38,-10 31,-21 22,-12 24,-3"))),
     Layer("eyes", "Augen", "Eyes", DARK, both(circle(10, 20, 3))),
     Layer("beak", "Schnabel", "Beak", ORANGE, poly([(-6.5, 14), (0, 18), (6.5, 14), (0, 6)], 1)))

make("chick-hatching", "Küken im Ei", "Hatching chick", "Küken, Ei, schlüpfen", "chick, egg, shell",
     Layer("chick", "Küken", "Chick", YELLOW, blob("-25,30! 25,30! 28,2 27,-16! -27,-16! -28,2")),
     Layer("cap", "Eierschale oben", "Shell cap", WHITE, blob("-28,24! -18,17! -9,25! 0,17! 9,25! 18,17! 28,24! 21,41 0,50 -21,41"), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, both(circle(10, 6, 3))),
     Layer("beak", "Schnabel", "Beak", ORANGE, poly([(-6, 1), (0, 5), (6, 1), (0, -7)], 1)),
     Layer("shell", "Eierschale unten", "Shell", WHITE, blob("-33,-7! -24,-15! -15,-7! -7,-15! 1,-7! 9,-15! 17,-7! 25,-15! 33,-7! 30,-28 18,-44 0,-48 -18,-44 -30,-28"), beside=True))

basket = blob("-36,2! 36,2! 31,-22 26,-40! 0,-43 -26,-40! -31,-22")
make("easter-basket", "Osterkorb", "Easter basket", "Osternest, Eier, Korb", "easter nest, eggs, hamper",
     Layer("handle", "Henkel", "Handle", BROWN, arc_line(0, 2, 33, 0, 180, 6, "flat")),
     Layer("blue", "Blaues Ei", "Blue egg", BLUE, ellipse(-19, 5, 11, 15), beside=True),
     Layer("pink", "Rosa Ei", "Pink egg", PINK, ellipse(19, 5, 11, 15), beside=True),
     Layer("yellow", "Gelbes Ei", "Yellow egg", YELLOW, ellipse(0, 9, 12, 16), beside=True),
     Layer("basket", "Korb", "Basket", TAN, basket, beside=True),
     Layer("weave", "Geflecht", "Weave", BROWN, join([rect(x - 6, y, x + 6, y + 4.4, 1.5) for x, y in (
         (-20, -14), (0, -14), (20, -14), (-10, -23), (10, -23), (-17, -32), (1, -32), (17, -32))])),
     Layer("rim", "Rand", "Rim", BROWN, rect(-41, -4, 41, 4, 4), beside=True))

wool = join([circle(x, y, 11) for x, y in ((-26, 8), (-14, 17), (1, 19), (14, 12), (-32, -6), (-24, -18), (-9, -21), (6, -19), (16, -8), (17, 4))], ellipse(-8, -1, 24, 19))
make("lamb", "Osterlamm", "Lamb", "Schaf, Lamm, Wolle", "sheep, easter, wool",
     Layer("legs", "Beine", "Legs", DARK, join(rect(-25, -44, -17, -20, 2), rect(3, -44, 11, -20, 2))),
     Layer("wool", "Wolle", "Wool", WHITE, wool, beside=True),
     Layer("ears", "Ohren", "Ears", DARK, join(ellipse(17, 26, 8, 4.4, 20), ellipse(43, 27, 8, 4.4, -20))),
     Layer("head", "Kopf", "Head", DARK, sym("0,14 10,10 9,-6 0,-16").turn(12).move(30, 17), beside=True),
     Layer("tuft", "Locken", "Curls", WHITE, join(circle(24, 32, 6), circle(33, 32, 6), circle(28, 35, 6)), beside=True),
     Layer("eyes", "Augen", "Eyes", WHITE, join(circle(26, 19, 2.2), circle(34.5, 18, 2.2))))

make("carrot", "Möhre", "Carrot", "Karotte, Gemüse, Hase", "vegetable, bunny food, orange",
     Layer("greens", "Kraut", "Greens", GREEN, join(petal(0, 12, 38, 13), petal(0, 12, 34, 13, 32), petal(0, 12, 34, 13, -32))),
     Layer("root", "Möhre", "Carrot", ORANGE, sym("0,18 13,15 16,4 9,-24 0,-50!"), beside=True),
     Layer("lines", "Rillen", "Grooves", "#c9601f", join(line([(-13, 5), (-3, 3.5)], 3.4), line([(12, -5), (3, -6)], 3.4),
                                                       line([(-8, -15), (0, -16.5)], 3.4), line([(6, -26), (0.6, -27)], 3.2)) & sym("0,18 13,15 16,4 9,-24 0,-50!")))

nest = join([stroke(p, 5) for p in ("-44,-6 -20,-16 10,-14 44,-4", "-42,-12 -10,-24 20,-22 42,-12", "-40,-4 -34,-20 -10,-34 16,-34 34,-22 40,-4",
                                    "-34,-22 -8,-30 18,-30 36,-18")], blob("-41,-5 -10,-13 41,-4 34,-22 14,-34 -12,-34 -34,-22"))
make("easter-nest", "Nest mit Eiern", "Nest with eggs", "Osternest, Eier, Vogelnest", "easter nest, eggs, bird",
     Layer("left", "Linkes Ei", "Left egg", SKY, ellipse(-20, 6, 12.5, 17, 14)),
     Layer("right", "Rechtes Ei", "Right egg", PINK, ellipse(20, 6, 12.5, 17, -14)),
     Layer("middle", "Mittleres Ei", "Middle egg", YELLOW, ellipse(0, 9, 13, 18), beside=True),
     Layer("nest", "Nest", "Nest", BROWN, nest, beside=True),
     Layer("straw", "Halme", "Straw", TAN, join(stroke("-30,-13 -8,-20 14,-18 30,-13", 3.4), stroke("-22,-25 -2,-28.6 20,-26", 3.4))))

make("willow", "Weidenkätzchen", "Pussy willow", "Palmkätzchen, Zweig, Frühling", "catkins, twig, spring",
     Layer("twigs", "Zweige", "Twigs", BROWN, join(stroke("-4,-50 -2,-10 -10,24 -14,40", [5, 3.4]), stroke("-3,-26 12,0 18,28", [4.6, 3.4]))),
     Layer("catkins", "Kätzchen", "Catkins", WHITE, join([ellipse(x, y, 5.6, 9, t) for x, y, t in (
         (-15, 45, 10), (-20, 21, 34), (20, 37, -8), (27, 17, -40), (19, -8, -48), (-13, -17, 46))]), beside=True))

make("hen", "Henne", "Hen", "Huhn, Ei, Bauernhof", "chicken, egg, farm",
     Layer("legs", "Beine", "Legs", ORANGE, join(line([(-6, -26), (-6, -42), (2, -42)], 4), line([(8, -26), (8, -42), (16, -42)], 4))),
     Layer("comb", "Kamm", "Comb", RED, join(circle(17, 38, 5.5), circle(25, 41, 5.5), circle(33, 37, 5.5), ellipse(35, 8.5, 5, 7))),
     Layer("body", "Körper", "Body", WHITE, blob("25,37 36,28 34,14 32,-8 20,-26 -2,-32 -26,-24 -40,-2 -46,22! -34,17 -26,16 -14,6 2,6 12,16 14,30"), beside=True),
     Layer("beak", "Schnabel", "Beak", ORANGE, poly([(34.5, 27), (46, 21), (34.5, 18)], 1), beside=True),
     Layer("wing", "Flügel", "Wing", SAND, blob("12,-2 8,-16 -8,-21 -26,-12! -18,-6 -8,0")),
     Layer("eye", "Auge", "Eye", DARK, circle(26.5, 26, 2.5)))
