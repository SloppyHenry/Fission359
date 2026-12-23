# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Christmas."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, leaf, line, poly, rect,
                     ring, sector, star, stroke, sym)
from .model import (BLUE, BROWN, DARK, FIR, GOLD, GREEN, LIME, ORANGE, RED, SAND, SKY, TAN, WHITE,
                    YELLOW, Layer, motif)


def make(*given):
    motif(given[0], "christmas", *given[1:])


def fir(width, top, bottom, tiers, sag=4.0):
    """A fir tree with hanging branches."""
    high = (top - bottom) / tiers
    points = ["0,%f!" % top]
    for i in range(tiers):
        w = width / 2 * (0.52 + 0.48 * (i + 1) / tiers) if tiers > 1 else width / 2
        y = top - high * (i + 1)
        points.append("%f,%f" % (w * 0.42, y + high * 0.42))
        points.append("%f,%f!" % (w, y))
        if i < tiers - 1:
            points.append("%f,%f" % (w * 0.72, y - sag * 0.55))
            points.append("%f,%f!" % (w * 0.42, y - sag * 0.2))
    points.append("0,%f" % (bottom - sag))
    return sym(" ".join(points))


def bow(x, y, k=1.0, ends=True):
    """A bow, about 40 wide."""
    loops = both(blob("2,1! 9,9 19,10 20,0 19,-9 9,-7"))
    tails = both(poly([(0, 0), (5, -2), (15, -19), (8.5, -17), (5.5, -22)], [0, 0, 1, 0.5, 1]))
    return join(loops, tails if ends else [], circle(0, 0, 5)).scale(k).move(x, y)


def holly(x, y, length, degrees):
    half = "0,0! 9,8 13,17! 11,23 16,33! 11,38 13,49! 6,54 0,66!"
    pts = [w for w in half.split()]
    left = ["-" + w for w in pts[-2:0:-1]]
    return blob(" ".join(pts + left)).scale(length / 66).turn(degrees).move(x, y)


tree = fir(80, 44, -36, 3)
make("fir-tree", "Tannenbaum", "Christmas tree", "Weihnachtsbaum, Christbaum, Tanne, Kugeln",
     "fir, xmas tree, baubles, decorated",
     Layer("trunk", "Stamm", "Trunk", BROWN, rect(-6, -50, 6, -37)),
     Layer("tree", "Baum", "Tree", GREEN, tree, beside=True),
     Layer("star", "Stern", "Star", YELLOW, star(0, 46, 5, 13, 6, tip=1, notch=0.5), beside=True),
     Layer("balls", "Kugeln", "Baubles", RED, join(
         [circle(x, y, 3.6) for x, y in ((2, 24), (-9, 9), (10, 3), (-19, -21), (-2, -14), (16, -24), (0, -31))])))

swirl = join(poly([(-5, -48), (5, -48), (3, -38), (-3, -38)], 1), sym("0,50! 15,16 43,-38! 22,-42 0,-39"))
bands = join([stroke("%f,%f %f,%f %f,%f" % p, 4.6) for p in (
    (-50, -34, 0, -29, 50, -14), (-45, -18, 0, -11, 40, 6), (-35, 3, 0, 10, 30, 24))])
make("fir-tree-garland", "Tannenbaum mit Girlande", "Tree with garland", "Weihnachtsbaum, Lichterkette, Tanne",
     "christmas tree, garland, fir", Layer("tree", "Baum", "Tree", FIR, swirl),
     Layer("garland", "Girlande", "Garland", GOLD, bands & swirl))

slices, y, w = [], -40, 45
for i in range(6):
    slices.append(rect(-w, y, w, y + 9, 4.4))
    y, w = y + 13.5, w - 7.3
make("fir-tree-modern", "Tannenbaum aus Balken", "Modern tree", "Weihnachtsbaum, schlicht, skandinavisch, Tanne",
     "christmas tree, simple, nordic, fir",
     Layer("bars", "Balken", "Bars", GREEN, join(slices, rect(-5, -53, 5, 50))),
     Layer("star", "Stern", "Star", GOLD, star(0, 52, 5, 12, 5.4, tip=1), beside=True))


def bauble(cap=GOLD):
    ball = circle(0, -8, 40)
    top = join(rect(-9, 29, 9, 39, 2), ring(0, 43, 8, 4))
    return ball, Layer("cap", "Aufhängung", "Cap", cap, top, beside=True)


ball, cap = bauble()
make("bauble-star", "Christbaumkugel mit Stern", "Bauble with star", "Weihnachtskugel, Baumschmuck, Stern",
     "christmas ball, ornament, star", Layer("ball", "Kugel", "Ball", RED, ball), cap,
     Layer("star", "Stern", "Star", YELLOW, star(0, -9, 5, 26, 11.5, tip=1.5, notch=1)))
ball, cap = bauble()
wave = [stroke([(x, y0 + (4 if i % 2 else -4)) for i, x in enumerate(range(-55, 56, 11))], 5) for y0 in (12, -28)]
make("bauble-waves", "Christbaumkugel mit Wellen", "Bauble with waves", "Weihnachtskugel, Baumschmuck, Wellen",
     "christmas ball, ornament, waves", Layer("ball", "Kugel", "Ball", BLUE, ball), cap,
     Layer("waves", "Wellen", "Waves", WHITE, join(wave) & ball),
     Layer("dots", "Punkte", "Dots", YELLOW, join([circle(x, -8, 3.6) for x in (-26, -13, 0, 13, 26)])))

spire = sym("0,34 7,30 15,16 17,6 10,-2! 14,-6 9,-14 4,-34 0,-52!")
make("bauble-spire", "Christbaumspitze", "Drop ornament", "Weihnachtskugel, Zapfen, Baumschmuck, Tropfen",
     "christmas ornament, icicle, finial",
     Layer("drop", "Zapfen", "Drop", RED, spire.scale(1.25)),
     Layer("cap", "Aufhängung", "Cap", GOLD, join(rect(-6, 39, 6, 48, 1.5), ring(0, 52, 7, 3)), beside=True),
     Layer("belt", "Band", "Belt", GOLD, rect(-40, 8, 40, 15) & spire.scale(1.25)),
     Layer("dots", "Punkte", "Dots", WHITE, join(circle(0, 27, 3.4), circle(-9, 23, 2.6), circle(9, 23, 2.6))))

bell = sym("0,38 14,33 21,16 24,-10 38,-26 37,-32! 0,-32")
make("bell", "Glocke", "Bell", "Weihnachtsglocke, läuten, Schleife", "christmas bell, ring, bow, jingle",
     Layer("clapper", "Klöppel", "Clapper", BROWN, circle(0, -36, 9)),
     Layer("bell", "Glocke", "Bell", GOLD, bell, beside=True),
     Layer("bow", "Schleife", "Bow", RED, bow(0, 38, 1.25), beside=True),
     Layer("rim", "Rand", "Rim", WHITE, rect(-26, -23, 26, -18, 2.4) & bell))

flame = blob("0,16! 6,6 5,-3 0,-6 -5,-3 -6,5")
make("candle", "Kerze", "Candle", "Adventskerze, Licht, Flamme, Advent", "advent candle, light, flame",
     Layer("holder", "Halter", "Holder", GOLD, join(sym("0,-34 34,-34 27,-46 0,-48"), arc_line(35, -36, 8, -110, 110, 5))),
     Layer("candle", "Kerze", "Candle", RED, rect(-12, -38, 12, 20, 2), beside=True),
     Layer("wax", "Wachs", "Wax", WHITE, blob("-13,22! 13,22! 12,6 9,2 6,7 3,8 0,-3 -3,-6 -6,0 -8,5 -12,8!")
           & rect(-12, -38, 12, 20, 2)),
     Layer("glow", "Schein", "Glow", YELLOW, circle(0, 34, 15)),
     Layer("flame", "Flamme", "Flame", ORANGE, flame.scale(0.75).move(0, 31.5)))

wreath = around(circle(33, 0, 13), 12) - circle(0, 0, 21)
wreath = wreath - rect(-16, -60, 16, -34)
make("wreath", "Türkranz", "Wreath", "Weihnachtskranz, Adventskranz, Schleife, Beeren", "christmas wreath, bow, berries",
     Layer("wreath", "Kranz", "Wreath", FIR, wreath),
     Layer("berries", "Beeren", "Berries", GOLD, join([circle(33, 0, 3.8).turn(a) for a in range(-30, 211, 30)])),
     Layer("bow", "Schleife", "Bow", RED, bow(0, -33, 1.15), beside=True))

ring_ = ellipse(0, -28, 48, 16)
candles = [(-30, -8), (-10, -3), (10, -3), (30, -8)]
make("advent-wreath", "Adventskranz", "Advent wreath", "Advent, vier Kerzen, Kranz", "advent, four candles, wreath",
     Layer("candles", "Kerzen", "Candles", RED, join([rect(x - 6, y - 24, x + 6, y + 18, 1.2) for x, y in candles])),
     Layer("wreath", "Kranz", "Wreath", FIR, ring_, beside=True),
     Layer("flames", "Flammen", "Flames", YELLOW, join([flame.scale(0.72).move(x, y + 22) for x, y in candles])),
     Layer("berries", "Beeren", "Berries", WHITE, join([circle(x, y, 3) for x, y in (
         (-34, -28), (-17, -35), (0, -28), (17, -35), (34, -28))])))

sock = blob("-22,24! 14,24! 14,-6 18,-18 32,-26 38,-38 30,-48 14,-47 -6,-38 -19,-24 -22,-4")
cuff = rect(-28, 22, 20, 40, 5)
toe = circle(33, -42, 18) & sock
heel = circle(-22, -24, 14) & sock
make("stocking", "Nikolausstiefel", "Stocking", "Nikolaus, Strumpf, Socke, Stiefel", "santa, sock, christmas stocking",
     Layer("stocking", "Strumpf", "Stocking", RED, sock), Layer("cuff", "Bund", "Cuff", WHITE, cuff, beside=True),
     Layer("patches", "Ferse und Spitze", "Heel and toe", GREEN, join(toe, heel)),
     Layer("star", "Stern", "Star", YELLOW, star(-3, 5, 5, 10, 4.6, tip=1)))


def gift(x, y, w, h, k):
    box_, lid = rect(x - w / 2, y, x + w / 2, y + h, 2), rect(x - w / 2 - 4, y + h - 2, x + w / 2 + 4, y + h + 10, 2)
    return box_, lid, join(rect(x - k / 2, y, x + k / 2, y + h + 10)), bow(x, y + h + 8, w / 46, ends=False)


body, lid, band, tie = gift(0, -44, 70, 50, 11)
make("gift", "Geschenk", "Gift", "Paket, Päckchen, Schleife, Bescherung", "present, box, parcel, bow",
     Layer("box", "Paket", "Box", RED, body), Layer("lid", "Deckel", "Lid", "#a3222d", lid, beside=True),
     Layer("ribbon", "Band", "Ribbon", GOLD, join(band, tie), beside=True))
a, b = gift(-20, -44, 40, 30, 7), gift(26, -44, 34, 52, 7)
make("gifts", "Geschenkestapel", "Pile of gifts", "Pakete, Päckchen, Geschenke, Bescherung", "presents, boxes, parcels",
     Layer("left", "Linkes Paket", "Left box", GREEN, join(a[0], a[1])),
     Layer("right", "Rechtes Paket", "Right box", BLUE, join(b[0], b[1]).move(3)),
     Layer("ribbons", "Bänder", "Ribbons", YELLOW, join(a[2], a[3], b[2].move(3), b[3].move(3)), beside=True))

man = join(circle(0, 28, 19), line([(-31, 0), (0, 5), (31, 0)], 17), rect(-15, -18, 15, 14, 6),
           line([(-7, -14), (-15, -39)], 18), line([(7, -14), (15, -39)], 18))
icing = join(arc_line(0, 28, 10, 215, 325, 3.4), circle(-7, 32, 2.6), circle(7, 32, 2.6),
             [line([(s * 32, -12), (s * 25, 14)], 3.8) & man for s in (-1, 1)],
             [line([(s * 28, -31), (s * 1, -40)], 3.8) & line([(s * 7, -14), (s * 15, -39)], 18) for s in (-1, 1)])
make("gingerbread-man", "Lebkuchenmann", "Gingerbread man", "Lebkuchen, Plätzchen, Keks, Männchen",
     "cookie, biscuit, gingerbread", Layer("cookie", "Lebkuchen", "Cookie", TAN, man),
     Layer("icing", "Zuckerguss", "Icing", WHITE, icing),
     Layer("buttons", "Knöpfe", "Buttons", RED, join(circle(0, 3, 3), circle(0, -8, 3))))

walls = rect(-32, -44, 32, 6)
roof = poly([(-46, 2), (0, 46), (46, 2), (38, -6), (0, 30), (-38, -6)], 3)
snow = blob("0,46 12,38 25,24 38,11 46,2 44,-5 39,-8 36,-1 31,-1 28,8 23,6 20,15 14,13 9,23 0,22 -9,23 -14,13 "
            "-20,15 -23,6 -28,8 -31,-1 -36,-1 -39,-8 -44,-5 -46,2 -38,11 -25,24 -12,38")
make("gingerbread-house", "Lebkuchenhaus", "Gingerbread house", "Hexenhaus, Knusperhaus, Lebkuchen, Zuckerguss",
     "gingerbread, icing, candy house",
     Layer("house", "Haus", "House", TAN, join(walls, poly([(-40, 0), (0, 40), (40, 0)]), rect(17, 14, 28, 42))),
     Layer("icing", "Zuckerguss", "Icing", WHITE, snow, beside=True),
     Layer("windows", "Fenster", "Windows", YELLOW, join(rect(-25, -22, -13, -10, 1), rect(13, -22, 25, -10, 1))),
     Layer("door", "Tür", "Door", BROWN, join(rect(-8, -44, 8, -24), circle(0, -24, 8))),
     Layer("heart", "Herz", "Heart", RED, heart(0, 6, 15)))

cane = stroke("-8,-50 -8,-20 -8,14 -4,28 10,36 24,28 28,14", 17)
cuts = join([line([(-22, y), (6, y + 16)], 7.5, "flat") for y in (-54, -37, -20, -3)],
            line([(-16, 26), (6, 20)], 7.5, "flat"), line([(3, 48), (10, 24)], 7.5, "flat"),
            line([(34, 36), (16, 22)], 7.5, "flat"))
make("candy-cane", "Zuckerstange", "Candy cane", "Süßigkeit, Zuckerstock, Lutscher", "sweet, peppermint, stick",
     Layer("cane", "Stange", "Cane", WHITE, cane), Layer("stripes", "Streifen", "Stripes", RED, cuts & cane))

make("holly", "Stechpalme", "Holly", "Ilex, Beeren, Blätter, Zweig", "ilex, berries, leaves, twig",
     Layer("leaves", "Blätter", "Leaves", FIR, join(holly(-4, -8, 56, 62), holly(4, -8, 56, -62))),
     Layer("veins", "Blattadern", "Veins", LIME, join(
         [stroke("%f,%f %f,%f" % (s * 13, 0.5, s * 38, 14), [4, 2.8]) for s in (-1, 1)])),
     Layer("berries", "Beeren", "Berries", RED, join(circle(-8, -10, 8), circle(8, -10, 8), circle(0, 3, 8), circle(0, -6, 4)), beside=True))

twigs = join(stroke("0,46 0,26 -6,8", 4.4), stroke("0,30 8,18 22,10", 4), stroke("-3,20 -12,14 -24,12", 4))
ml = [(-6, 9, 158, 38), (-6, 9, 196, 38), (22, 10, 215, 34), (22, 10, 255, 34), (-24, 12, 110, 34), (-24, 12, 150, 34)]
make("mistletoe", "Mistelzweig", "Mistletoe", "Mistel, Kuss, Beeren, Zweig", "kiss, berries, twig",
     Layer("leaves", "Blätter", "Leaves", GREEN, join(twigs, [
         stroke([(0, 0), (0, high / 2), (3, high)], [4, 12, 11, 7]).turn(d).move(x, y) for x, y, d, high in ml])),
     Layer("berries", "Beeren", "Berries", WHITE, join(circle(-7, 4, 6), circle(22, 8, 6), circle(-24, 11, 6)), beside=True),
     Layer("ribbon", "Schleife", "Ribbon", RED, bow(0, 44, 0.9, ends=False), beside=True))

make("poinsettia", "Weihnachtsstern (Blume)", "Poinsettia", "Weihnachtsstern, Blume, Blüte, Adventsstern",
     "flower, christmas star, blossom",
     Layer("leaves", "Blätter", "Leaves", FIR, around(leaf(0, 8, 42, 24), 5, 36)),
     Layer("petals", "Blütenblätter", "Petals", RED, around(leaf(0, 0, 44, 25), 5), beside=True),
     Layer("inner", "Innere Blätter", "Inner petals", "#e35d5d", around(leaf(0, 0, 24, 12), 5, 36)),
     Layer("centre", "Mitte", "Centre", YELLOW, circle(0, 0, 6)))

hat = blob("-38,-22! -30,8 -10,34 14,36 32,18 40,-4 34,-6 26,6 22,4 32,-10 38,-22!")
make("santa-hat", "Weihnachtsmütze", "Santa hat", "Nikolausmütze, Zipfelmütze, Mütze", "cap, santa claus, bobble hat",
     Layer("hat", "Mütze", "Hat", RED, hat), Layer("bobble", "Bommel", "Bobble", WHITE, circle(41, -8, 9.5), beside=True),
     Layer("brim", "Rand", "Brim", WHITE, rect(-46, -38, 36, -19, 9), beside=True))

beard = sym("0,2 20,6 34,20! 35,-4 30,-26 16,-42 0,-50")
make("santa", "Weihnachtsmann", "Santa Claus", "Nikolaus, Bart, Mütze", "father christmas, beard, saint nicholas",
     Layer("hat", "Mütze", "Hat", RED, blob("-30,18! -22,40 -4,54 20,52 38,36 45,18! 30,18!")),
     Layer("bobble", "Bommel", "Bobble", WHITE, circle(41, 13, 8), beside=True),
     Layer("face", "Gesicht", "Face", SAND, rect(-33, -20, 33, 22, 6), beside=True),
     Layer("beard", "Bart", "Beard", WHITE, beard, beside=True),
     Layer("brim", "Mützenrand", "Brim", WHITE, rect(-35, 14, 35, 27, 6), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, join(circle(-10, 9, 2.4), circle(10, 9, 2.4))),
     Layer("nose", "Nase", "Nose", RED, circle(0, 1.5, 5.6), beside=True),
     Layer("mouth", "Mund", "Mouth", RED, sector(0, -13, 8, 0, 180, 360)))

antler = join(stroke("8,16 16,26 20,46", [6.5, 4.4]), stroke("15,25 26,30 34,42", 4.6), stroke("18,34 10,40 9,48", 4.4))
head = sym("0,20 12,18 17,6 15,-12 17,-26 10,-38 0,-41")
make("reindeer", "Rentier", "Reindeer", "Hirsch, Elch, Rudolf, Geweih", "deer, antlers, red nose",
     Layer("antlers", "Geweih", "Antlers", BROWN, both(antler)),
     Layer("head", "Kopf", "Head", TAN, join(head, both(leaf(12, 10, 24, 12, -72))), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, join(circle(-8, 3, 2.8), circle(8, 3, 2.8))),
     Layer("nose", "Nase", "Nose", RED, circle(0, -26, 8.5)))

make("angel", "Engel", "Angel", "Weihnachtsengel, Flügel, Heiligenschein", "wings, halo, christmas",
     Layer("wings", "Flügel", "Wings", GOLD, both(blob("4,-2! 14,14 32,24 46,22 44,8 40,-6 28,-14 14,-14"))),
     Layer("dress", "Kleid", "Dress", WHITE, sym("0,10 8,8 16,-14 28,-42 26,-46! 0,-50"), beside=True),
     Layer("halo", "Heiligenschein", "Halo", YELLOW, ellipse(0, 45, 16, 7) - ellipse(0, 45, 11, 3)),
     Layer("head", "Kopf", "Head", SAND, circle(0, 21, 13), beside=True),
     Layer("heart", "Herz", "Heart", RED, heart(0, -12, 14)))

make("nativity", "Krippe", "Nativity", "Stall, Bethlehem, Weihnachtsgeschichte, Jesuskind", "stable, bethlehem, manger, crib",
     Layer("stable", "Stall", "Stable", BROWN, join(
         line([(-44, 2), (0, 30), (44, 2)], 7), rect(-36, -44, -29, 10), rect(29, -44, 36, 10), rect(-46, -48, 46, -42, 2))),
     Layer("star", "Stern", "Star", YELLOW, star(0, 43, 4, 15, 5, tip=0.8), beside=True),
     Layer("mary", "Maria", "Mary", BLUE, join(circle(-15, -5, 7.5), sym("0,0 6,-2 9,-20 11,-42! 0,-42").move(-15, 0))),
     Layer("joseph", "Josef", "Joseph", RED, join(circle(15, -1, 7.5), sym("0,4 6,2 9,-18 11,-42! 0,-42").move(15, 0))),
     Layer("faces", "Gesichter", "Faces", SAND, join(circle(-15, -6, 4.4), circle(15, -2, 4.4))),
     Layer("manger", "Futterkrippe", "Manger", GOLD, poly([(-11, -25), (11, -25), (7, -37), (7, -42), (-7, -42), (-7, -37)]),
           beside=True),
     Layer("child", "Kind", "Child", WHITE, ellipse(0, -24, 6.5, 4.4), beside=True))

tail = join([stroke("0,0 %s" % p, [9, 7, 3.4]) for p in ("-20,-2 -46,-14", "-18,-10 -38,-30", "-10,-18 -20,-42")])
make("comet-star", "Stern von Bethlehem", "Star of Bethlehem", "Komet, Schweif, Weihnachtsstern", "comet, tail, christmas star",
     Layer("tail", "Schweif", "Tail", GOLD, tail.move(16, 14)),
     Layer("star", "Stern", "Star", YELLOW, star(18, 16, 8, 27, 13, degrees=22.5, tip=0.8, notch=0.6), beside=True))

arch = sector(0, -30, 48, 40, 0, 180)
make("candle-arch", "Schwibbogen", "Candle arch", "Lichterbogen, Erzgebirge, Kerzen, Fenster", "christmas arch, candles, window light",
     Layer("arch", "Bogen", "Arch", BROWN, join(arch, rect(-50, -40, 50, -29, 2))),
     Layer("candles", "Kerzen", "Candles", WHITE, join([rect(-2.4, 46, 2.4, 60).move(0, -30).turn(a, 0, -30)
                                                       for a in (-72, -48, -24, 0, 24, 48, 72)]), beside=True),
     Layer("flames", "Flammen", "Flames", YELLOW, join([drop(0, 63, 8, 6.5).move(0, -30).turn(a, 0, -30)
                                                       for a in (-72, -48, -24, 0, 24, 48, 72)]), beside=True),
     Layer("trees", "Tannen", "Firs", GREEN, join(fir(22, -2, -29, 2, 2).move(-20, 0), fir(22, -2, -29, 2, 2).move(20, 0)), beside=True),
     Layer("star", "Stern", "Star", YELLOW, star(0, -10, 5, 11, 5, tip=0.8)))

make("lantern", "Laterne", "Lantern", "Licht, Kerze, Windlicht, Advent", "light, candle, advent, lamp",
     Layer("frame", "Rahmen", "Frame", DARK, join(
         poly([(-22, 22), (22, 22), (10, 38), (-10, 38)], 2), ring(0, 44, 9, 5), rect(-26, 17, 26, 24, 2),
         rect(-26, -48, 26, -40, 2), rect(-22, -42, 22, 20))),
     Layer("glass", "Glas", "Glass", SKY, rect(-16, -36, 16, 14, 2)),
     Layer("glow", "Schein", "Glow", YELLOW, circle(0, -4, 11.5)),
     Layer("candle", "Kerze", "Candle", RED, rect(-7, -36, 7, -14, 1), beside=True),
     Layer("flame", "Flamme", "Flame", ORANGE, flame.scale(0.6).move(0, -6.5)))

branch = join(stroke("-46,20 -10,8 36,-20", [6, 5, 4]),
              [stroke([(x, y), (x + dx * 0.6, y + dy * 0.45), (x + dx, y + dy)], [4.4, 3.2]) for x, y, dx, dy in (
                  (-36, 17, 11, 17), (-24, 13, 12, 17), (-12, 9, 13, 16), (0, 3, 14, 14), (12, -4, 14, 12), (24, -12, 14, 8),
                  (-38, 18, 1, -19), (-27, 14, 2, -20), (9, -2, 5, -19), (21, -10, 6, -16))])
make("fir-branch", "Tannenzweig mit Kugel", "Fir branch with bauble", "Zweig, Tanne, Kugel, Nadeln", "twig, pine, christmas ball, needles",
     Layer("branch", "Zweig", "Branch", FIR, branch),
     Layer("thread", "Faden", "Thread", GOLD, join(rect(-7.8, -19, -4.2, 6), rect(-11, -22, -1, -15, 1.5)), beside=True),
     Layer("ball", "Kugel", "Ball", RED, circle(-6, -36, 17), beside=True),
     Layer("shine", "Glanz", "Shine", WHITE, arc_line(-6, -36, 10.5, 110, 165, 3.4)))

make("cinnamon-star", "Zimtstern", "Cinnamon star", "Plätzchen, Keks, Zimt, Stern", "cookie, biscuit, star",
     Layer("cookie", "Plätzchen", "Cookie", BROWN, star(0, 0, 6, 46, 27, tip=5, notch=3)),
     Layer("icing", "Zuckerguss", "Icing", WHITE, star(0, 0, 6, 38, 22, tip=5, notch=3)))

make("nutcracker", "Nussknacker", "Nutcracker", "Soldat, Holzfigur, Erzgebirge", "soldier, wooden figure, toy",
     Layer("hat", "Hut", "Hat", DARK, join(rect(-13, 30, 13, 54, 3), rect(-17, 27, 17, 34, 2))),
     Layer("face", "Gesicht", "Face", SAND, rect(-13, 6, 13, 28, 2), beside=True),
     Layer("coat", "Jacke", "Coat", RED, join(rect(-17, -26, 17, 8, 3), both(line([(20, 1), (24, -20)], 9))), beside=True),
     Layer("legs", "Hose", "Trousers", BLUE, both(rect(3, -46, 14, -24)), beside=True),
     Layer("boots", "Stiefel", "Boots", DARK, both(rect(2.4, -54, 18, -43, 3)), beside=True),
     Layer("beard", "Bart", "Beard", WHITE, sym("0,14 6,15 10.5,12! 8,2 0,-4"), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, join(circle(-6, 21, 2), circle(6, 21, 2))),
     Layer("gold", "Goldknöpfe", "Gold", GOLD, join(rect(-17, -19, 17, -14.5), [circle(x, y, 2.2) for x in (-10, 10) for y in (-3, -10)],
                                             rect(-13, 40, 13, 45))))

make("sleigh", "Schlitten", "Sleigh", "Weihnachtsmann, Rentierschlitten, Geschenke", "santa, sledge, gifts",
     Layer("gifts", "Geschenke", "Gifts", GREEN, join(rect(-18, -6, 4, 26, 1.5), rect(8, -6, 22, 17, 1.5))),
     Layer("ribbons", "Bänder", "Ribbons", YELLOW, join(rect(-9.5, -6, -4.5, 26), rect(13, -6, 17, 17))),
     Layer("body", "Schlitten", "Body", RED, blob("-44,30! -32,28 -28,10 -16,2 10,0 24,2 32,14 42,16! 42,0 34,-18 16,-24 -14,-24 -34,-14 -40,8"),
           beside=True),
     Layer("runners", "Kufen", "Runners", GOLD, join(stroke("-44,-40 0,-40 30,-40 45,-34 46,-23 39,-20", 4.6),
                                                      line([(-20, -20), (-23, -40)], 4.6), line([(16, -20), (19, -40)], 4.6)), beside=True),
     Layer("swirl", "Verzierung", "Decoration", GOLD, stroke("-28,-6 -14,-13 2,-10 18,-6 30,-3", 4)))

make("pyramid", "Weihnachtspyramide", "Christmas pyramid", "Erzgebirge, Flügelrad, Kerzen", "carousel, candles, windmill",
     Layer("frame", "Gestell", "Frame", BROWN, join(rect(-34, -48, 34, -41, 1.5), rect(-26, -20, 26, -14, 1.5), rect(-18, 6, 18, 12, 1.5),
                                                  both(line([(28, -44), (8, 26)], 4.6)), rect(-2.2, 10, 2.2, 40))),
     Layer("wheel", "Flügelrad", "Wheel", SAND, join(both(blob("0,35! 20,43 44,41 42,33 20,30")), circle(0, 36, 5)), beside=True),
     Layer("firs", "Bäume", "Firs", GREEN, join(fir(17, -21, -41, 2, 0), fir(13, 5, -14, 2, 0)), beside=True),
     Layer("candles", "Kerzen", "Candles", RED, both(rect(33, -42, 38, -26, 0.8)), beside=True),
     Layer("flames", "Flammen", "Flames", YELLOW, both(drop(35.5, -23, 10, 6.5)), beside=True))
