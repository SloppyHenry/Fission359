# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Birthday."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, line, poly, rect, ring, sector, star,
                     stroke, sym)
from .model import (BLUE, BROWN, DARK, GOLD, GREEN, GREY, LIME, ORANGE, PINK, PURPLE, RED, SAND, SKY, TAN, WHITE, YELLOW,
                    Layer, motif)


def make(*given):
    motif(given[0], "birthday", *given[1:])


def drips(x0, x1, y, high, deep):
    """Icing that runs down: from x0 to x1, its top at y."""
    n = len(deep)
    w = (x1 - x0) / n
    points = ["%f,%f!" % (x0, y)]
    for i, d in enumerate(deep):
        x = x0 + (i + 0.5) * w
        points += ["%f,%f" % (x - w * 0.36, y - high - d * 0.5), "%f,%f" % (x, y - high - d), "%f,%f" % (x + w * 0.36, y - high - d * 0.5)]
        if i < n - 1:
            points.append("%f,%f" % (x + w / 2, y - high + 1.5))
    return blob(" ".join(points + ["%f,%f!" % (x1, y)]))


make("birthday-cake", "Geburtstagstorte", "Birthday cake", "Torte, Kuchen, Kerzen", "cake, candles, party",
     Layer("candles", "Kerzen", "Candles", BLUE, join([rect(x - 3, 10, x + 3, 32, 0.8) for x in (-20, 0, 20)])),
     Layer("flames", "Flammen", "Flames", ORANGE, join([drop(x, 35.4, 13, 7.5) for x in (-20, 0, 20)])),
     Layer("cake", "Kuchen", "Cake", TAN, rect(-38, -40, 38, 14, 4), beside=True),
     Layer("icing", "Zuckerguss", "Icing", PINK, drips(-38, 38, 14, 8, (7, 13, 6, 12, 8)) & rect(-38, -40, 38, 14, 4)),
     Layer("cream", "Füllung", "Filling", WHITE, rect(-38, -27, 38, -21)),
     Layer("plate", "Teller", "Plate", GREY, rect(-49, -47, 49, -40, 3), beside=True))

make("cupcake", "Muffin", "Cupcake", "Törtchen, Cupcake, Kirsche", "muffin, cake, cherry",
     Layer("cream", "Creme", "Cream", PINK, blob("0,32 10,29 13,20 23,16 25,7 35,2 34,-9 24,-12 0,-12 -24,-12 -34,-9 -35,2 -25,7 -23,16 -13,20 -10,29")),
     Layer("case", "Förmchen", "Case", PURPLE, poly([(-32, -8), (32, -8), (23, -48), (-23, -48)], 2), beside=True),
     Layer("folds", "Falten", "Folds", WHITE, join([line([(x, -8), (x * 0.74, -48)], 3.6, "flat") for x in (-20, -7, 7, 20)])
           & poly([(-32, -8), (32, -8), (23, -48), (-23, -48)], 2)),
     Layer("cherry", "Kirsche", "Cherry", RED, circle(0, 38, 9), beside=True),
     Layer("sprinkles", "Streusel", "Sprinkles", YELLOW, join([line([(x, y), (x + 4 * c, y + 4 * s)], 3.4) for x, y, c, s in (
         (-14, 11, 1, 0.5), (4, 14, 1, -0.6), (-22, -3, 0.6, 1), (-5, 0, 1, 0.2), (11, -2, 0.7, 1), (24, -3, 1, -0.5))])))

make("balloon", "Luftballon", "Balloon", "Ballon, Party, Feier", "party, celebration, helium",
     Layer("string", "Schnur", "String", GREY, stroke("0,-20 5,-30 -4,-39 2,-50", 3.4)),
     Layer("balloon", "Ballon", "Balloon", RED, join(sym("0,50 22,43 31,22 22,-4 0,-18"), poly([(0, -14), (7, -23), (-7, -23)], 1.5)), beside=True),
     Layer("shine", "Glanz", "Shine", WHITE, stroke("-20,25 -17,33 -10,39", 4)))

balls = [(-22, 14, 17, YELLOW, "left", "Linker", "Left"), (22, 14, 17, BLUE, "right", "Rechter", "Right"), (0, 28, 19, RED, "middle", "Mittlerer", "Middle")]
make("balloons", "Luftballons", "Balloons", "Ballons, Party, Feier", "party, celebration, bunch",
     Layer("strings", "Schnüre", "Strings", GREY, join(stroke("0,2 1,-20 0,-50", 3.4), both(stroke("22,-9 13,-22 0,-38", 3.4)))),
     *[Layer(i, d + " Ballon", e + " balloon", c, join(ellipse(x, y, r, r * 1.16), poly([(x, y - r * 1.1), (x + 4, y - r * 1.1 - 6), (x - 4, y - r * 1.1 - 6)], 1)),
             beside=True) for x, y, r, c, i, d, e in balls])

cone = poly([(-28, -40), (28, -40), (0, 34)], [2, 2, 1])
make("party-hat", "Partyhut", "Party hat", "Hütchen, Feier, Fasching", "cone, celebration, carnival",
     Layer("hat", "Hut", "Hat", BLUE, cone),
     Layer("stripes", "Streifen", "Stripes", YELLOW, join(line([(-40, -24), (30, -2)], 7, "flat"), line([(-30, 2), (30, 20)], 7, "flat"),
                                                       line([(-24, -46), (40, -26)], 7, "flat")) & cone),
     Layer("bobble", "Bommel", "Bobble", RED, star(0, 37, 9, 13, 8, tip=1.5, notch=0.8), beside=True))

flags = [(-39, 8.4, RED), (-19.5, 2.6, YELLOW), (0, 0.6, BLUE), (19.5, 2.6, GREEN), (39, 8.4, PINK)]
make("bunting", "Wimpelkette", "Bunting", "Girlande, Wimpel, Party", "garland, pennants, party",
     *[Layer(n, d, e, c, poly([(x - 7.6, y + 5.6 + t), (x + 7.6, y + 5.6 - t), (x + t * .6, y - 19)], 0.8))
       for (x, y, c), t, n, d, e in zip(flags, (2.6, 1.2, 0, -1.2, -2.6), ("one", "two", "three", "four", "five"),
                                       ("Wimpel 1", "Wimpel 2", "Wimpel 3", "Wimpel 4", "Wimpel 5"), ("Flag 1", "Flag 2", "Flag 3", "Flag 4", "Flag 5"))],
     Layer("string", "Band", "String", WHITE, stroke("-52,19 -26,9 0,6 26,9 52,19", 4.4), beside=True))

make("party-popper", "Konfettikanone", "Party popper", "Konfetti, Tröte, Feier", "confetti, celebration, cone",
     Layer("cone", "Tüte", "Cone", PURPLE, blob("-46,-46! -22,14! -6,6 8,-10 14,-22!")),
     Layer("stripes", "Streifen", "Stripes", YELLOW, join(line([(-42, -14), (-16, -40)], 6, "flat"), line([(-34, 6), (4, -32)], 6, "flat"))
           & blob("-46,-46! -22,14! -6,6 8,-10 14,-22!")),
     Layer("streamers", "Luftschlangen", "Streamers", RED, join(stroke("-8,14 -14,24 -4,32 -10,44", 4.4), stroke("16,-10 26,-14 32,-4 44,-10", 4.4))),
     Layer("confetti", "Konfetti", "Confetti", BLUE, join(circle(8, 12, 3.4), circle(12, 34, 3.4), circle(36, 12, 3.4), rect(20, -36, 26, -30, 1).turn(20, 23, -33),
                                                      rect(-34, 26, -28, 32, 1).turn(30, -31, 29))),
     Layer("stars", "Sterne", "Stars", GOLD, join(star(26, 26, 5, 8, 3.8, tip=0.8), star(40, 38, 5, 6.6, 3.2, tip=0.7), star(4, 46, 5, 6, 3, tip=0.7))))

make("lollipop", "Lutscher", "Lollipop", "Lolli, Süßigkeit, Bonbon", "candy, sweet, sugar",
     Layer("stick", "Stiel", "Stick", WHITE, rect(-3, -52, 3, -8, 1.5)),
     Layer("candy", "Bonbon", "Candy", PINK, circle(0, 16, 32), beside=True),
     Layer("swirl", "Spirale", "Swirl", RED, (around(blob("0,0! 11,8 17,22 10,34! 22,30! 25,14 14,2"), 6) | circle(0, 0, 9)).move(0, 16) & circle(0, 16, 32)))

make("ice-cream", "Eis in der Waffel", "Ice cream", "Eistüte, Eiswaffel, Kugel, Sommer", "cone, scoop, summer",
     Layer("cone", "Waffel", "Cone", TAN, poly([(-20, 0), (20, 0), (0, -52)], [1, 1, 3])),
     Layer("grid", "Waffelmuster", "Waffle grid", BROWN, join(line([(-24, -4), (12, -40)], 3.4, "flat"), line([(-8, -2), (20, -30)], 3.4, "flat"),
                                                         line([(24, -4), (-12, -40)], 3.4, "flat"), line([(8, -2), (-20, -30)], 3.4, "flat"))
           & poly([(-20, 0), (20, 0), (0, -52)], [1, 1, 3])),
     Layer("strawberry", "Erdbeerkugel", "Strawberry scoop", PINK, join(circle(-12, 10, 16), rect(-28, -2, 2, 4, 3)), beside=True),
     Layer("mint", "Minzkugel", "Mint scoop", "#9fd9bd", join(circle(12, 10, 16), rect(-2, -2, 28, 4, 3)), beside=True),
     Layer("vanilla", "Vanillekugel", "Vanilla scoop", YELLOW, circle(0, 31, 17), beside=True),
     Layer("cherry", "Kirsche", "Cherry", RED, circle(3, 49, 7), beside=True))

make("donut", "Donut", "Doughnut", "Kringel, Gebäck, Süßes", "donut, pastry, sweet",
     Layer("dough", "Teig", "Dough", TAN, ring(0, 0, 45, 13)),
     Layer("icing", "Glasur", "Icing", PINK, blob([(r * c, r * s) for r, (c, s) in zip((39, 35, 40, 36, 39, 34, 40, 36, 39, 35, 40, 36),
                                                    ((1, 0), (.866, .5), (.5, .866), (0, 1), (-.5, .866), (-.866, .5), (-1, 0), (-.866, -.5), (-.5, -.866),
                                                     (0, -1), (.5, -.866), (.866, -.5)))]) - circle(0, 0, 17)),
     Layer("sprinkles", "Streusel", "Sprinkles", WHITE, join([rect(-1.8, 23, 1.8, 31, 1.8).turn(t, 0, 27).turn(a) for a, t in (
         (0, 30), (45, -40), (90, 70), (135, 10), (180, -60), (225, 40), (270, -20), (315, 80))])))

make("crown", "Krone", "Crown", "König, Königin, Prinzessin, Geburtstagskind", "king, queen, princess, royal",
     Layer("crown", "Krone", "Crown", GOLD, join(poly([(-38, -30), (38, -30), (46, 22), (20, -2), (0, 32), (-20, -2), (-46, 22)], [2, 2, 1, 1, 1, 1, 1]),
                                              circle(-46, 24, 6), circle(0, 35, 6), circle(46, 24, 6))),
     Layer("band", "Reif", "Band", RED, rect(-33, -24, 33, -14, 2)),
     Layer("gems", "Edelsteine", "Gems", BLUE, join(poly([(0, 12), (6, 3), (0, -6), (-6, 3)], 0.8), both(circle(26, -8, 3)))))

make("birthday-present", "Geschenk mit Punkten", "Dotted present", "Geschenk, Päckchen, Überraschung", "gift, box, surprise",
     Layer("box", "Paket", "Box", SKY, rect(-36, -46, 36, 20, 3)),
     Layer("dots", "Punkte", "Dots", WHITE, join([circle(s * x, y, 3.6) for s in (-1, 1) for x, y in ((14, 10), (27, 1), (14, -18), (27, -27), (14, -37))])),
     Layer("ribbon", "Band", "Ribbon", RED, join(rect(-5, -46, 5, 20), rect(-36, -12, 36, -5))),
     Layer("bow", "Schleife", "Bow", RED, join(both(blob("0,20! 6,38 20,44 27,34 16,24")), circle(0, 21, 6)), beside=True))

make("milkshake", "Milchshake", "Milkshake", "Getränk, Strohhalm, Becher", "drink, straw, cup",
     Layer("straw", "Strohhalm", "Straw", RED, line([(6, 20), (14, 50), (25, 50)], 5)),
     Layer("cream", "Sahne", "Cream", WHITE, join(circle(-12, 19, 11), circle(12, 19, 11), circle(0, 27, 12)), beside=True),
     Layer("glass", "Glas", "Glass", SKY, poly([(-26, 18), (26, 18), (17, -44), (-17, -44)], [2, 2, 5, 5]), beside=True),
     Layer("shake", "Shake", "Shake", PINK, poly([(-21, 12), (21, 12), (13.4, -39), (-13.4, -39)], [1, 1, 4, 4])),
     Layer("cherry", "Kirsche", "Cherry", RED, circle(-5, 41, 7), beside=True))
