# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Winter."""

from .christmas import fir
from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, leaf, line, poly, rect, regular,
                     ring, sector, star, stroke, sym)
from .model import (BLUE, BROWN, DARK, FIR, GOLD, GREEN, GREY, NAVY, ORANGE, PINK, RED, SAND, SKY, TAN, WHITE, YELLOW,
                    Layer, motif)


def make(*given):
    motif(given[0], "winter", *given[1:])


def flake(name, german, english, area, words_de="Schnee, Eis, Kristall", words_en="snow, ice, crystal"):
    make("snowflake-" + name, "Schneeflocke, " + german, "Snowflake, " + english, "Schneeflocke, " + words_de,
         "snowflake, " + words_en, Layer("flake", "Flocke", "Flake", SKY, area))


def twigs(*pairs, w=4.5):
    """Side branches: how far out they begin and how long they are, at 60 degrees."""
    return [line([(0, y), (s * 0.866 * n, y + 0.5 * n)], w) for y, n in pairs for s in (-1, 1)]


flake("classic", "klassisch", "classic", around(join(line([(0, 0), (0, 47)], 5), twigs((16, 15), (30, 13))), 6))
flake("star", "Stern", "star", join(star(0, 0, 6, 24, 13, tip=1, notch=1), around(join(
    line([(0, 15), (0, 44)], 5), twigs((31, 13)), circle(0, 45, 4.4)), 6)))
flake("fern", "Farn", "fern", around(join(line([(0, 0), (0, 48)], 4.4), twigs((12, 9), (21, 15), (30.5, 12), (40, 7), w=4)), 6))
flake("plates", "Plättchen", "plates", join(regular(0, 0, 6, 20, 90, 1) - regular(0, 0, 6, 12, 90, 1),
      regular(0, 0, 6, 5.5, 90), around(join(line([(0, 18), (0, 34)], 5), regular(0, 40, 6, 9.5, 90, 1)), 6)))
flake("hearts", "Herzen", "hearts", around(join(line([(0, 0), (0, 34)], 4.6), heart(0, 38, 18), twigs((14, 7))), 6),
      "Schnee, Eis, Kristall, Herz", "snow, ice, crystal, heart")
flake("diamonds", "Rauten", "diamonds", join(ring(0, 0, 10, 5.4), around(join(
    line([(0, 8), (0, 26)], 5), poly([(0, 21), (9, 35), (0, 49), (-9, 35)], 1.2) - poly([(0, 29), (4, 35), (0, 41), (-4, 35)], 0.4),
    ), 6), around(join(line([(0, 8), (0, 20)], 5), circle(0, 21, 4.4)), 6, 30)))
flake("rings", "Ringe", "rings", join(ring(0, 0, 26, 20.5), around(join(line([(0, 0), (0, 42)], 5), twigs((31, 11))), 6),
      circle(0, 0, 8)))
flake("simple", "schlicht", "simple", around(join(line([(0, 0), (0, 45)], 9), twigs((22, 18), w=9)), 6))

make("snowman", "Schneemann", "Snowman", "Schnee, Hut, Karotte, Schal", "snow, hat, carrot, scarf",
     Layer("arms", "Arme", "Arms", BROWN, both(join(line([(12, -8), (46, 12)], 4), line([(36, 6), (35, 19)], 4)))),
     Layer("body", "Körper", "Body", WHITE, join(circle(0, -24, 26), circle(0, 12, 17)), beside=True),
     Layer("hat", "Hut", "Hat", DARK, join(rect(-12, 26, 12, 47, 2), rect(-20, 23, 20, 29, 2)), beside=True),
     Layer("band", "Hutband", "Hat band", RED, rect(-12, 29, 12, 34)),
     Layer("scarf", "Schal", "Scarf", RED, join(blob("-15,2 0,-3 15,2 17,-4 0,-10 -17,-4"), poly([(5, -5), (13, -5), (16, -24), (7, -25)], 1.4)),
           beside=True),
     Layer("nose", "Nase", "Nose", ORANGE, poly([(-1, 13), (-1, 7.6), (15, 8.5)], 0.6)),
     Layer("buttons", "Augen und Knöpfe", "Eyes and buttons", DARK, join(
         circle(-6, 17, 2.2), circle(6, 17, 2.2), circle(0, -20, 2.6), circle(0, -31, 2.6))))

make("mitten", "Fäustling", "Mitten", "Handschuh, warm, Strick", "glove, warm, knitted",
     Layer("mitten", "Handschuh", "Mitten", RED, blob("-19,-26! -21,-4 -24,18 -14,40 4,43 18,30 19,10 28,18 38,14 36,2 26,-12 19,-26!")),
     Layer("cuff", "Bund", "Cuff", WHITE, rect(-25, -44, 25, -26, 4), beside=True),
     Layer("flake", "Flocke", "Flake", WHITE, around(join(line([(0, 0), (0, 13)], 3.6), circle(0, 13, 3.2)), 6).move(-3, 15)))

knit = sym("0,34 20,29 32,10 34,-14! 0,-14")
make("bobble-hat", "Bommelmütze", "Bobble hat", "Pudelmütze, Strickmütze, warm", "beanie, woolly hat, knitted",
     Layer("hat", "Mütze", "Hat", BLUE, knit), Layer("bobble", "Bommel", "Bobble", WHITE, circle(0, 38, 11), beside=True),
     Layer("cuff", "Umschlag", "Cuff", NAVY, rect(-38, -32, 38, -13, 5), beside=True),
     Layer("zigzag", "Zickzack", "Zigzag", WHITE, line([(x, 8 if i % 2 else 0) for i, x in enumerate(range(-45, 46, 9))], 4.4) & knit))

make("scarf", "Schal", "Scarf", "warm, Strick, Fransen", "warm, knitted, fringe",
     Layer("back", "Hinteres Ende", "Back end", "#a3222d", join(line([(-6, 4), (-16, -32)], 16, "flat"),
                                                  [line([(x, -31), (x - 2, -42)], 3.6) for x in (-22, -16, -10.4)])),
     Layer("loop", "Schlinge", "Loop", RED, ellipse(0, 20, 36, 20) - blob("-23,25 0,32 23,25 0,16"), beside=True),
     Layer("front", "Vorderes Ende", "Front end", RED, join(line([(8, 10), (16, -34)], 18, "flat"),
                                                   [line([(x, -33), (x + 1.6, -46)], 3.6) for x in (9.6, 16.5, 23.4)]), beside=True),
     Layer("stripes", "Streifen", "Stripes", WHITE, join(line([(-8, -16), (34, -9)], 4.4, "flat"), line([(-8, -26), (36, -18.7)], 4.4, "flat"))
           & line([(8, 10), (16, -34)], 18, "flat")))

make("ice-skate", "Schlittschuh", "Ice skate", "Eislaufen, Kufe, Eis", "skating, blade, rink",
     Layer("boot", "Stiefel", "Boot", WHITE, blob("-28,40! 4,40! 6,20 10,6 24,-2 36,-8 38,-20! -26,-20! -24,0 -26,20")),
     Layer("cuff", "Schaft", "Cuff", RED, rect(-31, 33, 7, 45, 3), beside=True),
     Layer("laces", "Schnürung", "Laces", RED, join(line([(-9, 24), (13, 27)], 3.8), line([(-9, 14), (18, 18)], 3.8), line([(-6, 3), (26, 10)], 3.8))
           & blob("-28,40! 4,40! 6,20 10,6 24,-2 36,-8 38,-20! -26,-20! -24,0 -26,20")),
     Layer("sole", "Sohle", "Sole", BROWN, rect(-29, -26, 40, -19, 2), beside=True),
     Layer("blade", "Kufe", "Blade", GREY, join(rect(-20, -38, -14, -25), rect(20, -38, 26, -25), stroke("-34,-40 0,-41 34,-41 45,-36 46,-29", 5)), beside=True))

make("sled", "Holzschlitten", "Wooden sled", "Rodeln, Schlitten, Rodel", "sledding, toboggan, sledge",
     Layer("runners", "Kufen", "Runners", RED, join(stroke("-46,-24 0,-26 26,-24 42,-10 40,8 28,10", 6),
                                              rect(-31, -25, -25, 6), rect(8, -25, 14, 6))),
     Layer("seat", "Sitz", "Seat", TAN, join(rect(-44, 4, 26, 11, 2), rect(-44, 15, 26, 22, 2), rect(-31, 5, -25, 20), rect(8, 5, 14, 20)), beside=True),
     Layer("rope", "Seil", "Rope", GOLD, stroke("29,14 40,24 46,40", 3.8), beside=True))

make("skis", "Ski", "Skis", "Skifahren, Stöcke, Piste, Berge", "skiing, poles, slope, mountains",
     Layer("poles", "Stöcke", "Poles", DARK, both(join(line([(-40, -40), (34, 38)], 3.6), ring(-31, -30.6, 7, 3.6), line([(30, 33.8), (38, 42)], 7)) - rect(-9, -70, 9, 70))),
     Layer("skis", "Ski", "Skis", RED, both(sym("0,52! 4.4,45 5.4,36! 5.4,-42! 3,-46 0,-47").move(9.5)), beside=True),
     Layer("bindings", "Bindungen", "Bindings", YELLOW, both(join(rect(4.1, -10, 14.9, -2), rect(4.1, 10, 14.9, 14.5)))))

make("penguin", "Pinguin", "Penguin", "Südpol, Eis, Vogel", "south pole, ice, bird",
     Layer("feet", "Füße", "Feet", ORANGE, both(ellipse(12, -44, 11, 5.6))),
     Layer("body", "Körper", "Body", DARK, join(sym("0,46 18,38 24,18 28,-10 24,-34 0,-44"), both(blob("22,12! 34,2 41,-16 36,-20 26,-8"))), beside=True),
     Layer("belly", "Bauch", "Belly", WHITE, join(sym("0,12 14,6 19,-14 14,-32 0,-38"), circle(-7.5, 20, 9), circle(7.5, 20, 9), rect(-8, 2, 8, 24))),
     Layer("eyes", "Augen", "Eyes", DARK, both(circle(6.5, 21, 2.7))),
     Layer("beak", "Schnabel", "Beak", ORANGE, poly([(-7, 14.5), (7, 14.5), (0, 5)], 1.5)),
     Layer("scarf", "Schal", "Scarf", RED, blob("-24,4 0,-3 24,4 25,-3 0,-10 -25,-3") & sym("0,46 18,38 24,18 28,-10 24,-34 0,-44")))

make("polar-bear", "Eisbär", "Polar bear", "Nordpol, Bär, Eis", "north pole, bear, arctic",
     Layer("bear", "Bär", "Bear", WHITE, blob("-46,-4 -40,16 -18,24 8,22 20,28! 25,34 31,29! 42,24 50,12 46,5 34,4! 28,-6 28,-32! 13,-32! 11,-12! "
                                          "-8,-13! -12,-32! -29,-32! -29,-14! -36,-14! -38,-32! -48,-32!")),
     Layer("nose", "Nase und Auge", "Nose and eye", DARK, join(circle(48.5, 11, 3.6), circle(35, 18, 2.4)), beside=True),
     Layer("ice", "Eisscholle", "Ice floe", SKY, blob("-54,-32! 50,-32! 40,-42 6,-41 -14,-46 -44,-42"), beside=True))

globe = circle(0, 10, 38)
make("snow-globe", "Schneekugel", "Snow globe", "Glaskugel, Schnee, Andenken", "glass ball, snow, souvenir",
     Layer("glass", "Glas", "Glass", SKY, globe),
     Layer("snow", "Schnee", "Snow", WHITE, blob("-60,-12! -20,-6 6,-14 60,-8! 60,-60! -60,-60!") & circle(0, 10, 34)),
     Layer("tree", "Baum", "Tree", FIR, join(fir(34, 34, -10, 3, 2), rect(-3, -18, 3, -10))),
     Layer("flakes", "Flocken", "Flakes", WHITE, join([circle(x, y, 2.4) for x, y in (
         (-22, 20), (-13, 33), (22, 18), (14, 34), (-24, 5), (25, 3))])),
     Layer("base", "Sockel", "Base", BROWN, join(poly([(-28, -22), (28, -22), (34, -42), (-34, -42)], 2), rect(-38, -48, 38, -40, 2)), beside=True),
     Layer("plate", "Schild", "Plate", GOLD, rect(-13, -35, 13, -28, 2)))

make("winter-house", "Verschneites Haus", "Snowy house", "Hütte, Schnee, Dorf, Kamin", "cabin, snow, village, chimney",
     Layer("house", "Haus", "House", RED, join(rect(-28, -36, 28, 12), poly([(-32, 6), (0, 38), (32, 6)]), rect(14, 14, 24, 42))),
     Layer("roof", "Schneedach", "Snowy roof", WHITE, join(line([(-39, 6), (0, 43), (39, 6)], 9), rect(11, 40, 27, 46, 3)), beside=True),
     Layer("windows", "Fenster", "Windows", YELLOW, join(circle(0, 20, 6), rect(-22, -14, -10, -1, 1), rect(10, -14, 22, -1, 1))),
     Layer("door", "Tür", "Door", BROWN, rect(-7, -36, 7, -14, 2)),
     Layer("ground", "Schnee", "Snow", WHITE, blob("-50,-40 -42,-32 -24,-33 0,-36 24,-32 44,-33 50,-40 40,-46 0,-47 -40,-46"), beside=True))

make("snowy-firs", "Verschneiter Wald", "Snowy forest", "Tannen, Schnee, Wald, Bäume", "firs, snow, trees, woods",
     Layer("firs", "Tannen", "Firs", FIR, join(fir(33, 28, -32, 3, 3).move(-33, 0), fir(32, 20, -32, 3, 3).move(34, 0), fir(42, 48, -32, 3, 3))),
     Layer("caps", "Schneehauben", "Snow caps", WHITE, join(
         [blob("0,0! 5,-7 9,-15! 5,-13 3,-18 0,-14 -4,-18 -5,-13 -9,-15! -5,-7").scale(k).move(x, y)
          for x, y, k in ((-33, 28, 0.86), (34, 20, 0.82), (0, 48, 1.12))])
           & join(fir(33, 28, -32, 3, 3).move(-33, 0), fir(32, 20, -32, 3, 3).move(34, 0), fir(42, 48, -32, 3, 3))),
     Layer("ground", "Schnee", "Snow", WHITE, blob("-52,-38 -36,-30 -14,-33 8,-29 34,-32 52,-37 40,-44 0,-45 -42,-44"), beside=True))

make("icicles", "Eiszapfen", "Icicles", "Eis, Frost, Dachrinne", "ice, frost, roof edge",
     Layer("ice", "Eis", "Ice", SKY, join([
         poly([(x0, 20), (x1, 20), (x1, 9), ((x0 + x1) / 2, 9 - n), (x0, 9)], [0, 0, 0, 1.2, 0]) for x0, x1, n in (
             (-47, -32, 27), (-32, -14, 42), (-14, 0, 26), (0, 18, 52), (18, 34, 36), (34, 47, 22))])),
     Layer("snow", "Schnee", "Snow", WHITE, blob("-52,20 -38,30 -20,28 0,33 22,28 40,31 52,20 42,13 28,17 14,11 0,16 -16,11 -30,16 -44,12"), beside=True))

make("cocoa", "Heißer Kakao", "Hot cocoa", "Tasse, Becher, Schokolade, warm, Marshmallow", "mug, cup, hot chocolate, warm",
     Layer("steam", "Dampf", "Steam", GREY, join([stroke([(x, 30), (x + 4, 36), (x - 2, 42), (x + 2, 49)], 4) for x in (-20, -6, 8)])),
     Layer("mug", "Becher", "Mug", RED, join(rect(-34, -42, 20, 14, 6), arc_line(20, -13, 15, -95, 95, 7))),
     Layer("cream", "Sahne", "Cream", WHITE, blob("-34,12 -27,22 -14,21 -4,26 8,21 18,21 20,12 -8,8"), beside=True),
     Layer("flake", "Flocke", "Flake", WHITE, around(join(line([(0, 0), (0, 14)], 3.8), circle(0, 14, 3.4)), 6).move(-7, -17)))

make("igloo", "Iglu", "Igloo", "Eis, Schneehaus, Nordpol", "ice, snow house, arctic",
     Layer("igloo", "Iglu", "Igloo", SKY, join(sector(-6, -26, 42, 0, 0, 180), rect(-48, -30, 50, -25, 1), sector(28, -26, 21, 0, 0, 180))),
     Layer("bricks", "Fugen", "Joints", WHITE, join(
         rect(-60, -14, 60, -10.4), rect(-60, 1.4, 60, 5), rect(-34, -25, -30.4, -12), rect(-16, -25, -12.4, -12),
         rect(-24, -12, -20.4, 3), rect(-4, -12, -0.4, 3), rect(-14, 3, -10.4, 20), rect(6, 3, 9.6, 20))
           & (sector(-6, -26, 38, 0, 0, 180) - sector(28, -26, 24.6, 0, 0, 180))),
     Layer("door", "Eingang", "Door", NAVY, sector(30, -26, 12.5, 0, 0, 180)))

make("snow-shovel", "Schneeschaufel", "Snow shovel", "Schneeschieber, räumen, Winterdienst", "shovelling, clear snow, tool",
     Layer("handle", "Stiel", "Handle", TAN, join(line([(0, -8), (0, 40)], 6), rect(-13, 38, 13, 45, 3))),
     Layer("blade", "Blatt", "Blade", BLUE, sym("0,-2 22,-3 25,-10 24,-44! 0,-46"), beside=True),
     Layer("snow", "Schnee", "Snow", WHITE, blob("-20,-28 -10,-20 2,-23 12,-18 20,-26 19,-38 0,-40 -19,-38")))

make("winter-owl", "Eule mit Mütze", "Owl with hat", "Uhu, Kauz, Vogel, Mütze", "bird, woolly hat, night",
     Layer("body", "Körper", "Body", TAN, sym("0,24 20,24 30,4 30,-22 18,-42 0,-46")),
     Layer("wings", "Flügel", "Wings", BROWN, both(blob("30,6! 35,-8 31,-28 21,-38! 19,-20 24,-4"))),
     Layer("belly", "Bauch", "Belly", SAND, sym("0,-10 12,-12 15,-26 8,-38 0,-40")),
     Layer("eyes", "Augen", "Eyes", WHITE, both(circle(11, 6, 10))),
     Layer("pupils", "Pupillen", "Pupils", DARK, both(circle(10, 6, 4.6))),
     Layer("beak", "Schnabel", "Beak", ORANGE, poly([(-5, 1), (5, 1), (0, -9)], 1.2), beside=True),
     Layer("hat", "Mütze", "Hat", RED, sym("0,43 14,39 23,22! 0,19"), beside=True),
     Layer("bobble", "Bommel", "Bobble", WHITE, circle(0, 45, 7.5), beside=True))

make("ski-mountain", "Berg im Schnee", "Snowy mountain", "Gipfel, Alpen, Berge", "peak, alps, mountains",
     Layer("mountains", "Berge", "Mountains", NAVY, poly([(-50, -32), (-16, 34), (2, 4), (16, 22), (50, -32)], [2, 2, 1, 2, 2])),
     Layer("snow", "Schnee", "Snow", WHITE, join(poly([(-60, 60), (-60, 6), (-28, 6), (-23, -4), (-16, 7), (-10, -2), (-5, 7), (2, 7), (2, 60)]),
                                               poly([(2.5, 60), (2.5, 10), (10, 10), (14, 2), (19, 10), (40, 10), (40, 60)]))
           & poly([(-50, -32), (-16, 34), (2, 4), (16, 22), (50, -32)], [2, 2, 1, 2, 2])),
     Layer("sun", "Sonne", "Sun", YELLOW, circle(33, 26, 9.5)))
