# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Wedding and love."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, leaf, line, poly, rect, ring,
                     sector, star, stroke, sym)
from .model import BLUE, BROWN, DARK, GOLD, GREEN, GREY, LIME, PINK, RED, SAND, SKY, WHITE, YELLOW, Layer, motif


def make(*given):
    motif(given[0], "love", *given[1:])


make("heart", "Herz", "Heart", "Liebe, Valentinstag, Muttertag", "love, valentine, mother's day",
     Layer("heart", "Herz", "Heart", RED, heart(0, 0, 100)),
     Layer("shine", "Glanz", "Shine", WHITE, stroke("-37,12 -34,24 -23,31", 5.5)))
make("two-hearts", "Zwei Herzen", "Two hearts", "Liebe, Paar, Hochzeit", "love, couple, wedding",
     Layer("large", "Großes Herz", "Large heart", RED, heart(-14, 6, 70).turn(12, -14, 6)),
     Layer("small", "Kleines Herz", "Small heart", PINK, heart(26, -14, 46).turn(-14, 26, -14), beside=True))
make("heart-arrow", "Herz mit Pfeil", "Heart with arrow", "Liebe, Amor, Verliebt", "love, cupid, in love",
     Layer("arrow", "Pfeil", "Arrow", GOLD, join(line([(-44, -24), (44, 24)], 5), poly([(54, 29.5), (36, 30), (45, 13)], 1),
                                            [line([(x, y), (x - 11, y + 4)], 4.6) for x, y in ((-34, -18.5), (-42, -23))],
                                            [line([(x, y), (x - 4, y - 11)], 4.6) for x, y in ((-34, -18.5), (-42, -23))])),
     Layer("heart", "Herz", "Heart", RED, heart(0, 0, 66), beside=True))
make("rings", "Eheringe", "Wedding rings", "Hochzeit, Ringe, Verlobung", "marriage, engagement, bands",
     Layer("left", "Linker Ring", "Left ring", GOLD, ring(-19, -8, 29, 21)),
     Layer("right", "Rechter Ring", "Right ring", "#f0cf6a", ring(19, -8, 29, 21) - (circle(0, 11.5, 9) & ring(-19, -8, 29, 21)), beside=True),
     Layer("heart", "Herz", "Heart", RED, heart(0, 34, 24)))
make("diamond-ring", "Verlobungsring", "Engagement ring", "Diamant, Antrag, Schmuck", "diamond, proposal, jewellery",
     Layer("ring", "Ring", "Ring", GOLD, ring(0, -18, 32, 24)),
     Layer("diamond", "Diamant", "Diamond", SKY, poly([(-15, 44), (15, 44), (25, 32), (0, 10), (-25, 32)], 1), beside=True),
     Layer("facets", "Facetten", "Facets", WHITE, join(poly([(-7, 44), (7, 44), (10, 34), (-10, 34)]), poly([(-9.6, 30), (9.6, 30), (0, 13.6)]))))
make("dove", "Taube", "Dove", "Frieden, Hochzeit, Kommunion, Zweig", "peace, wedding, olive branch",
     Layer("twig", "Zweig", "Twig", GREEN, join(stroke("38,14 44,2 42,-14", 3.6), leaf(43, 4, 13, 7, -70), leaf(43, -2, 13, 7, 70), leaf(42, -10, 14, 7, -110), leaf(42, -10, 13, 7, 170))),
     Layer("dove", "Taube", "Dove", WHITE, blob("40,15! 33,22 24,20 16,10 4,10! 6,30 -8,48! -26,34 -30,12 -26,0! -38,-4 -52,-2! -44,-10 -48,-18! -32,-20 -16,-20 6,-18 22,-6 28,8"), beside=True),
     Layer("eye", "Auge", "Eye", DARK, circle(27.5, 14.5, 2.2)),
     Layer("wing", "Federn", "Feathers", SKY, join(stroke("-3,8 -8,18 -9,30", 3.6), stroke("-12,3 -18,12 -20,24", 3.6))))
make("love-letter", "Liebesbrief", "Love letter", "Brief, Umschlag, Post, Einladung", "envelope, mail, invitation",
     Layer("envelope", "Umschlag", "Envelope", WHITE, rect(-48, -32, 48, 32, 3)),
     Layer("folds", "Falz", "Folds", PINK, join(line([(-70, 49), (0, -6), (70, 49)], 4.4, "flat"), both(line([(-70, -54), (-15, 1)], 4.4, "flat")))
           & rect(-48, -32, 48, 32, 3)),
     Layer("seal", "Herz", "Seal", RED, heart(0, -3, 32)))


def rose(x, y, r):
    c = circle(x, y, r)
    return c, join(arc_line(x, y, r * 0.62, 20, 200, r * 0.2), arc_line(x, y, r * 0.62, 235, 345, r * 0.2), circle(x, y, r * 0.24))


blooms = [(-17, 13, 13), (17, 13, 13), (0, 30, 13), (0, -3, 13)]
make("bouquet", "Brautstrauß", "Bouquet", "Blumen, Strauß, Rosen, Hochzeit", "flowers, roses, wedding, bunch",
     Layer("leaves", "Blätter", "Leaves", GREEN, join(both(join(leaf(-14, 6, 34, 15, 68), leaf(-14, 14, 32, 14, 36), leaf(-10, -4, 30, 13, 100))), leaf(0, 32, 21, 12), ellipse(0, 10, 20, 18))),
     Layer("paper", "Papier", "Paper", WHITE, poly([(-27, 8), (27, 8), (8, -26), (16, -50), (-16, -50), (-8, -26)], [2, 2, 3, 1, 1, 3]), beside=True),
     Layer("roses", "Rosen", "Roses", PINK, join([rose(*b)[0] for b in blooms]), beside=True),
     Layer("petals", "Blütenblätter", "Petals", RED, join([rose(*b)[1] for b in blooms])),
     Layer("ribbon", "Band", "Ribbon", RED, join(rect(-11, -30, 11, -23, 2), both(blob("2,-26! 12,-19 20,-22 18,-31 10,-32"))), beside=True))
make("wedding-cake", "Hochzeitstorte", "Wedding cake", "Torte, Kuchen, Feier", "cake, tiers, celebration",
     Layer("tiers", "Torte", "Tiers", WHITE, join(rect(-38, -42, 38, -18, 2), rect(-26, -20, 26, 4, 2), rect(-15, 2, 15, 24, 2))),
     Layer("garlands", "Girlanden", "Garlands", PINK, join(
         [arc_line(x, -20, 8.78, 200, 340, 4.2) for x in (-24.75, -8.25, 8.25, 24.75)], [arc_line(x, 1, 7.6, 200, 340, 4) for x in (-14.3, 0, 14.3)],
         [arc_line(x, 20, 5.75, 200, 340, 3.8) for x in (-5.4, 5.4)])),
     Layer("plate", "Platte", "Plate", GOLD, rect(-48, -49, 48, -42, 2), beside=True),
     Layer("heart", "Herz", "Heart", RED, heart(0, 34, 22), beside=True))
make("love-lock", "Liebesschloss", "Love lock", "Schloss, Herz, Brücke, Schlüsselloch", "padlock, heart, bridge",
     Layer("shackle", "Bügel", "Shackle", GREY, join(arc_line(0, 24, 18, 0, 180, 8, "flat"), rect(-22, 8, -14, 25), rect(14, 8, 22, 25))),
     Layer("lock", "Schloss", "Lock", RED, heart(0, -8, 78), beside=True),
     Layer("keyhole", "Schlüsselloch", "Keyhole", DARK, join(circle(0, -2, 6), poly([(-2.6, -4), (2.6, -4), (5.4, -20), (-5.4, -20)], 0.8))))
make("heart-key", "Herzschlüssel", "Heart key", "Schlüssel, Liebe, Zuhause", "key, love, home",
     Layer("key", "Schlüssel", "Key", GOLD, join(heart(0, 28, 46) - heart(0, 27.6, 25), rect(-3.6, -48, 3.6, 12, 1.5), rect(0, -44, 15, -37, 1), rect(0, -31, 12, -24, 1),
                                            rect(-8, 1, 8, 7, 2))))
make("champagne", "Sektgläser", "Champagne glasses", "Sekt, anstoßen, Prost, Silvester", "toast, cheers, new year, party",
     Layer("glasses", "Gläser", "Glasses", SKY, both(join(blob("-9,30! 9,30! 8,4 0,-8 -8,4"), rect(-2.2, -44, 2.2, -4), rect(-11, -47, 11, -42, 1.5)).turn(-17).move(-20, 0))),
     Layer("wine", "Sekt", "Wine", YELLOW, both(blob("-5.2,18! 5.2,18! 4,5 0,-1.6 -4,5").turn(-17).move(-20, 0))),
     Layer("hearts", "Herzen", "Hearts", RED, join(heart(0, 46, 14), heart(-17, 47, 9), heart(17, 47, 9))))
make("infinity-heart", "Unendliche Liebe", "Infinite love", "Unendlichkeit, Herz, ewig, Jahrestag", "infinity, forever, anniversary",
     Layer("band", "Schleife", "Band", RED, join(stroke("0,0! 14,14 32,19 47,2 34,-17 16,-12 0,0!", 7), stroke("0,0! -14,14 -32,19 -47,2 -34,-17 -16,-12 0,0!", 7))),
     Layer("heart", "Herz", "Heart", PINK, heart(0, 0, 25), beside=True))
make("love-birds", "Liebespaar aus Vögeln", "Love birds", "Vögel, Paar, Turteltauben, Zweig", "birds, couple, branch",
     Layer("branch", "Zweig", "Branch", BROWN, join(stroke("-50,-26 0,-30 50,-25", 5), stroke("36,-27 44,-34 48,-36", 4))),
     Layer("left", "Linker Vogel", "Left bird", BLUE, blob("-4,6! -10,14 -20,13 -26,4 -38,-14 -48,-44! -36,-38 -24,-27 -12,-26 -5,-14"), beside=True),
     Layer("right", "Rechter Vogel", "Right bird", RED, blob("4,6! 10,14 20,13 26,4 38,-14 48,-44! 36,-38 24,-27 12,-26 5,-14"), beside=True),
     Layer("wings", "Flügel", "Wings", SKY, both(blob("15,-3! 22,-2 28,-8 32,-22! 20,-18 14,-12"))),
     Layer("eyes", "Augen", "Eyes", WHITE, both(circle(13, 5.5, 2.4))),
     Layer("beaks", "Schnäbel", "Beaks", YELLOW, both(poly([(6, 8), (6, 1), (0.5, 3.4)], 0.5)), beside=True),
     Layer("heart", "Herz", "Heart", PINK, heart(0, 28, 20)))
