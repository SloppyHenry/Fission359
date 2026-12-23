# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stars and sky."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, join, leaf, line, poly, rect, ring, sector, star,
                     stroke, sym)
from .model import (BLUE, DARK, GOLD, GREEN, GREY, LIME, NAVY, ORANGE, PINK, PURPLE, RED, SKY, WHITE, YELLOW, Layer,
                    motif)


def make(*given):
    motif(given[0], "sky", *given[1:])


make("star", "Stern", "Star", "fünfzackig, Himmel, Auszeichnung", "five-pointed, sky, award",
     Layer("star", "Stern", "Star", YELLOW, star(0, 0, 5, 50, 23, tip=5, notch=3)))
faceted = star(0, 0, 5, 50, 20)
make("star-faceted", "Facettenstern", "Faceted star", "Stern, zweifarbig, Sheriffstern", "two-tone, nautical, barn star",
     Layer("star", "Stern", "Star", GOLD, faceted),
     Layer("shade", "Schattenseiten", "Shaded sides", YELLOW, around(poly([(0, 0), (0, 50), (-20 * 0.5878, 20 * 0.809)]), 5) - circle(0, 0, 5)))
make("star-eight", "Achtzackiger Stern", "Eight-pointed star", "Stern, Windrose, Polarstern", "star, north star, sparkle",
     Layer("long", "Lange Strahlen", "Long rays", GOLD, star(0, 0, 4, 50, 12)),
     Layer("short", "Kurze Strahlen", "Short rays", YELLOW, star(0, 0, 4, 32, 14, degrees=45), beside=True),
     Layer("centre", "Mitte", "Centre", WHITE, circle(0, 0, 7)))
make("shooting-star", "Sternschnuppe", "Shooting star", "Wunsch, Komet, Nacht", "wish, comet, night",
     Layer("tail", "Schweif", "Tail", SKY, join(stroke("12,10 -14,0 -44,-28", [6, 5, 4]), stroke("4,22 -20,14 -46,-6", [6, 5, 4]), stroke("22,0 0,-16 -20,-42", [6, 5, 4]))),
     Layer("star", "Stern", "Star", YELLOW, star(20, 18, 5, 29, 13.5, degrees=110, tip=2.5, notch=1.5), beside=True))
make("moon", "Mond", "Moon", "Mondsichel, Nacht, Gute Nacht", "crescent, night, good night",
     Layer("moon", "Mond", "Moon", YELLOW, circle(0, 0, 45) - circle(20, 9, 37)),
     Layer("stars", "Sterne", "Stars", WHITE, join(star(18, 14, 5, 12, 5.6, tip=1), star(33, -10, 5, 8, 3.8, tip=1))))
make("moon-sleeping", "Schlafender Mond", "Sleeping moon", "Mond, Schlaf, Nacht, Kinderzimmer", "sleep, night, nursery",
     Layer("moon", "Mond", "Moon", YELLOW, blob("12,46! -12,42 -32,24 -38,0 -32,-24 -12,-42 12,-46! 0,-32 -2,-18 5,-12 -1,-7 6,-3 15,2! 4,8 -2,18 0,32")),
     Layer("eye", "Auge", "Eye", DARK, arc_line(-13, 7, 6, 200, 340, 3.4)),
     Layer("cheek", "Wange", "Cheek", ORANGE, circle(-17, -11, 4.6)),
     Layer("star", "Stern", "Star", WHITE, star(27, 24, 5, 12, 5.6, tip=1)))
make("sun", "Sonne", "Sun", "Sommer, Wetter, Sonnenschein", "summer, weather, sunshine",
     Layer("rays", "Strahlen", "Rays", ORANGE, around(poly([(-6, 29), (6, 29), (0, 49)], 1), 12)),
     Layer("sun", "Sonne", "Sun", YELLOW, circle(0, 0, 24)))
make("sun-face", "Lachende Sonne", "Smiling sun", "Sonne, Gesicht, Sommer, fröhlich", "face, summer, happy",
     Layer("rays", "Strahlen", "Rays", ORANGE, around(blob("-7,24! -5,36 3,48! 6,36 8,24!"), 10)),
     Layer("sun", "Gesicht", "Face", YELLOW, circle(0, 0, 30), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, both(ellipse(10, 7, 3, 4.2))),
     Layer("cheeks", "Wangen", "Cheeks", ORANGE, both(circle(17.5, -4, 4.2))),
     Layer("mouth", "Mund", "Mouth", RED, sym("0,-7 10,-6! 7,-15 0,-18")))
cloud = join(circle(-20, -4, 17), circle(2, 9, 22), circle(24, -4, 17), rect(-32, -21, 34, -6, 7))
make("cloud", "Wolke", "Cloud", "Himmel, Wetter, bewölkt", "sky, weather, cloudy",
     Layer("cloud", "Wolke", "Cloud", WHITE, cloud))
make("rain-cloud", "Regenwolke", "Rain cloud", "Regen, Wetter, Tropfen", "rain, weather, drops",
     Layer("cloud", "Wolke", "Cloud", GREY, cloud.move(0, 14)),
     Layer("drops", "Tropfen", "Drops", BLUE, join([drop(x, y, 17, 9.5) for x, y in ((-20, -24), (1, -31), (22, -24))])))
make("cloud-sun", "Sonne mit Wolke", "Sun behind a cloud", "Wetter, heiter, Sommer", "weather, partly cloudy, summer",
     Layer("rays", "Strahlen", "Rays", ORANGE, around(rect(-2.4, 24, 2.4, 34, 2.3), 10).move(14, 14)),
     Layer("sun", "Sonne", "Sun", YELLOW, circle(14, 14, 19)),
     Layer("cloud", "Wolke", "Cloud", WHITE, cloud.scale(0.95).move(-6, -14), beside=True))
make("rainbow", "Regenbogen", "Rainbow", "bunt, Himmel, Wolken, Hoffnung", "colourful, sky, clouds, hope",
     *[Layer(i, d, e, c, sector(0, -24, 48 - 7 * n, 41 - 7 * n, 0, 180)) for n, (i, d, e, c) in enumerate((
         ("red", "Rot", "Red", RED), ("orange", "Orange", "Orange", ORANGE), ("yellow", "Gelb", "Yellow", YELLOW), ("green", "Grün", "Green", GREEN), ("blue", "Blau", "Blue", BLUE)))],
     Layer("clouds", "Wolken", "Clouds", WHITE, both(join(circle(-41, -26, 11), circle(-29, -21, 12), circle(-17, -27, 10), rect(-45, -37, -14, -27, 4))), beside=True))
make("saturn", "Planet mit Ring", "Ringed planet", "Saturn, Weltraum, Planet, All", "saturn, space, universe",
     Layer("planet", "Planet", "Planet", ORANGE, circle(0, 0, 27)),
     Layer("bands", "Bänder", "Bands", YELLOW, stroke("-40,14 0,15 40,24", 5) & circle(0, 0, 27)),
     Layer("ring", "Ring", "Ring", PURPLE, ((ellipse(0, 0, 51, 15) - ellipse(0, 0, 39, 7)) - (rect(-26.8, 0, 26.8, 20) & circle(0, 0, 27))).turn(16), beside=True),
     Layer("stars", "Sterne", "Stars", WHITE, join(star(-34, 26, 4, 8, 3.2, tip=0.4), star(34, -28, 4, 8, 3.2, tip=0.4))))
make("rocket", "Rakete", "Rocket", "Weltraum, Astronaut, Start, Kinderzimmer", "space, astronaut, launch",
     Layer("flame", "Flamme", "Flame", ORANGE, sym("0,-20 9,-22 7,-36 0,-50!")),
     Layer("fins", "Flossen", "Fins", RED, both(blob("12,2! 26,-12 28,-32! 18,-24 8,-22!"))),
     Layer("body", "Rumpf", "Body", WHITE, sym("0,50! 12,34 16,10 9,-24! 0,-24"), beside=True),
     Layer("tip", "Spitze", "Tip", RED, sym("0,50! 12,34 16,10 9,-24! 0,-24") & rect(-30, 28, 30, 60)),
     Layer("window", "Fenster", "Window", NAVY, circle(0, 13, 8.4)),
     Layer("glass", "Glas", "Glass", SKY, circle(0, 13, 4.8)))
make("compass-rose", "Windrose", "Compass rose", "Kompass, Norden, Seefahrt, Himmelsrichtung", "compass, north, sailing, directions",
     Layer("ring", "Ring", "Ring", GOLD, ring(0, 0, 33, 28)),
     Layer("minor", "Nebenrichtungen", "Minor points", SKY, star(0, 0, 4, 40, 12, degrees=45), beside=True),
     Layer("major", "Hauptrichtungen", "Major points", NAVY, star(0, 0, 4, 50, 14), beside=True),
     Layer("light", "Helle Seiten", "Light sides", RED, around(poly([(0, 0), (0, 50), (-9.9, 9.9)]), 4) - circle(0, 0, 5)))
make("hot-air-balloon", "Heißluftballon", "Hot-air balloon", "Ballon, Fliegen, Reise, Abenteuer", "flying, travel, adventure",
     Layer("ropes", "Seile", "Ropes", DARK, both(line([(13, -14), (7, -36)], 3))),
     Layer("envelope", "Hülle", "Envelope", RED, sym("0,50 25,42 35,20 26,-2 14,-17! 0,-19"), beside=True),
     Layer("stripes", "Streifen", "Stripes", YELLOW, join(sym("0,50 9,40 12,20 9,-2 5.4,-18! 0,-19"), both(blob("22,45! 26,28 24,8 15,-17! 40,-20! 50,20 40,45!") - blob("26,45! 31,24 29,4 17,-17! 60,-17! 60,45!")))
           & sym("0,50 25,42 35,20 26,-2 14,-17! 0,-19")),
     Layer("basket", "Korb", "Basket", "#80502f", rect(-10, -50, 10, -35, 3), beside=True))
