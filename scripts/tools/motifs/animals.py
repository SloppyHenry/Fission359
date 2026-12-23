# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Animals."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, leaf, line, petal, poly, rect,
                     ring, sector, stroke, sym)
from .model import (BLUE, BROWN, DARK, FIR, GOLD, GREEN, GREY, LIME, NAVY, ORANGE, PINK, PURPLE, RED, SAND, SKY, TAN,
                    WHITE, YELLOW, Layer, motif)


def make(*given):
    motif(given[0], "animals", *given[1:])


make("cat", "Katze", "Cat", "Kater, Haustier, sitzend", "kitty, pet, sitting",
     Layer("tail", "Schwanz", "Tail", DARK, stroke("14,-40 32,-42 40,-28 33,-14 38,0", 8)),
     Layer("cat", "Katze", "Cat", DARK, blob("-20,50! -10,41 6,41 16,50! 19,32 15,18 10,10! 20,-6 24,-28 22,-46! -24,-46! -24,-24 -16,-4 -12,10! -20,18 -23,34"), beside=True),
     Layer("face", "Gesicht", "Face", YELLOW, join(ellipse(-10, 29, 3.6, 4), ellipse(6, 29, 3.6, 4))),
     Layer("nose", "Nase", "Nose", PINK, sym("0,4 4,3 0,-3!").move(-2, 19)),
     Layer("bib", "Latz", "Bib", WHITE, sym("0,8 8,4 9,-10 0,-20").move(-3, -10)))
make("cat-face", "Katzengesicht", "Cat face", "Katze, Kater, Schnurrhaare", "kitty, whiskers, pet",
     Layer("head", "Kopf", "Head", ORANGE, sym("0,28 13,30! 33,45! 38,14 36,-14 20,-32 0,-36")),
     Layer("ears", "Ohren innen", "Inner ears", PINK, both(poly([(20, 29), (30, 37), (31.5, 20)], 1))),
     Layer("muzzle", "Schnauze", "Muzzle", WHITE, sym("0,-10 14,-10 16,-20 0,-29")),
     Layer("eyes", "Augen", "Eyes", DARK, both(ellipse(15, 5, 4, 5.4))),
     Layer("nose", "Nase", "Nose", RED, sym("0,-9 6,-10 0,-17!"), beside=True),
     Layer("whiskers", "Schnurrhaare", "Whiskers", DARK, both(join(line([(33, -9), (52, -5)], 3.2), line([(33, -17), (51, -20)], 3.2))), beside=True))
make("dog", "Hundegesicht", "Dog face", "Hund, Welpe, Haustier", "puppy, pet, hound",
     Layer("head", "Kopf", "Head", SAND, sym("0,34 20,32 30,14 27,-12 18,-32 0,-38")),
     Layer("patch", "Fleck", "Patch", TAN, ellipse(13, 12, 9.5, 11)),
     Layer("ears", "Ohren", "Ears", BROWN, both(blob("16,32! 32,32 42,12 38,-12 29,-10 28,8")), beside=True),
     Layer("eyes", "Augen", "Eyes", DARK, both(circle(12, 11, 4))),
     Layer("muzzle", "Schnauze", "Muzzle", WHITE, ellipse(0, -16.5, 18, 15.5)),
     Layer("nose", "Nase", "Nose", DARK, sym("0,-7 8.5,-9 0,-17")),
     Layer("tongue", "Zunge", "Tongue", RED, sym("0,-21 5,-22! 5,-30 0,-34"), beside=True))
make("paw", "Pfote", "Paw print", "Pfotenabdruck, Hund, Katze, Haustier", "dog, cat, pet, footprint",
     Layer("paw", "Pfote", "Paw", BROWN, join(sym("0,4 14,-2 28,-20 24,-36 12,-38 0,-34"), both(join(ellipse(12, 28, 9, 14, -8), ellipse(34, 8, 8.4, 13, -28))))))
make("fish", "Fisch", "Fish", "Meer, Aquarium, Angeln, Goldfisch", "sea, aquarium, fishing, goldfish",
     Layer("fins", "Flossen", "Fins", "#c9601f", join(blob("26,0! 42,24 50,26! 45,0 50,-26! 42,-24"), blob("-16,16! 0,34 16,30! 16,12"), blob("-8,-18! 2,-32 12,-30! 10,-14"))),
     Layer("body", "Körper", "Body", ORANGE, blob("-46,0 -34,14 -12,22 12,16 32,0! 12,-16 -12,-22 -34,-14"), beside=True),
     Layer("stripes", "Streifen", "Stripes", WHITE, join(stroke("-15,30 -10,0 -15,-30", 6.5), stroke("7,30 12,0 7,-30", 5.5)) & blob("-46,0 -34,14 -12,22 12,16 32,0! 12,-16 -12,-22 -34,-14")),
     Layer("eye", "Auge", "Eye", DARK, circle(-30, 4, 3.4)))
make("whale", "Wal", "Whale", "Blauwal, Meer, Ozean", "blue whale, sea, ocean",
     Layer("spout", "Fontäne", "Spout", SKY, both(stroke("-14,22 -14,34 -21,40 -28,36", 4.4), -14)),
     Layer("body", "Körper", "Body", BLUE, blob("-48,-8 -42,12 -20,21 6,14 24,-4 34,8! 28,24 18,28! 32,32 40,22! 46,32 54,30! 52,16 42,8! 40,-14 22,-30 -10,-34 -38,-28")),
     Layer("belly", "Bauch", "Belly", WHITE, blob("-45,-12! -20,-14 6,-20 24,-29! 4,-34.4 -14,-34.2 -38,-28") & blob("-44,-8 -38,8 -20,17 6,10 24,-8 34,4 40,8! 37,-13 22,-26.6 -10,-30.4 -36,-25")),
     Layer("eye", "Auge", "Eye", DARK, circle(-30, 0, 3)))
make("butterfly", "Schmetterling", "Butterfly", "Falter, Frühling, Flügel", "moth, spring, wings",
     Layer("wings", "Flügel", "Wings", PURPLE, both(join(blob("0,6! 16,34 38,42 46,26 38,6 18,-2 0,-2!"), blob("0,2! 16,2 34,-6 34,-26 22,-36 8,-22 0,-10!")))),
     Layer("spots", "Flecken", "Spots", YELLOW, both(join(blob("13,12! 22,28 34,32 38,22 30,10"), ellipse(21, -17, 6.4, 8.4, 30)))),
     Layer("body", "Körper", "Body", DARK, join(sym("0,20 4,14 4,-14 0,-26"), both(stroke("0,16 5,30 13,38", 3.4)), both(circle(14, 39, 2.8))), beside=True))
bee = ellipse(0, -8, 31, 22)
make("bee", "Biene", "Bee", "Honig, Hummel, Sommer, Imker", "honey, bumblebee, summer",
     Layer("wings", "Flügel", "Wings", SKY, join(ellipse(-7, 23, 11, 20, 18), ellipse(14, 22, 11, 20, -22))),
     Layer("body", "Körper", "Body", YELLOW, bee, beside=True),
     Layer("stripes", "Streifen", "Stripes", DARK, join(rect(-11, -40, -2, 40), rect(7, -40, 16, 40)) & bee),
     Layer("sting", "Stachel", "Sting", DARK, poly([(29, -4), (41, -9), (29, -13)], 1), beside=True),
     Layer("face", "Auge", "Eye", DARK, circle(-20, -4, 3.2)),
     Layer("feelers", "Fühler", "Feelers", DARK, join(stroke("-25,6 -30,16 -38,20", 3.4), stroke("-29,2 -38,8 -46,8", 3.4)), beside=True))
make("ladybird", "Marienkäfer", "Ladybird", "Käfer, Glück, Glückskäfer", "ladybug, beetle, luck",
     Layer("feelers", "Fühler", "Feelers", DARK, both(stroke("6,34 10,44 18,48", 3.6))),
     Layer("legs", "Beine", "Legs", DARK, both(join(line([(28, 12), (40, 18)], 4.4), line([(32, -6), (45, -7)], 4.4), line([(26, -24), (38, -32)], 4.4)))),
     Layer("head", "Kopf", "Head", DARK, circle(0, 26, 15), beside=True),
     Layer("wings", "Flügel", "Wings", RED, ellipse(0, -8, 33, 34), beside=True),
     Layer("dots", "Punkte", "Dots", DARK, join(rect(-1.9, -43, 1.9, 27) & ellipse(0, -8, 33, 34), both(join(circle(14, 9, 5.4), circle(19, -11, 5.4), circle(11, -26, 4.6))))),
     Layer("eyes", "Augen", "Eyes", WHITE, both(circle(7, 32, 2.8))))
make("bird", "Vogel", "Bird", "Rotkehlchen, Singvogel, Garten", "robin, songbird, garden",
     Layer("legs", "Beine", "Legs", DARK, join(line([(-4, -26), (-6, -42)], 3.6), line([(8, -26), (8, -42)], 3.6), line([(-16, -43), (-4, -43)], 3.6), line([(5, -43), (17, -43)], 3.6))),
     Layer("body", "Körper", "Body", BROWN, blob("22,38 34,30 37,14 32,-10 16,-26 -6,-28 -26,-14 -50,-10! -50,2! -32,6 -16,18 4,30"), beside=True),
     Layer("breast", "Brust", "Breast", ORANGE, blob("35,22! 34,-4 22,-19 8,-22! 4,-6 12,10 24,14") & blob("22,35 31,28 34,14 29,-9 15,-23 -6,-25 -26,-11 4,27")),
     Layer("wing", "Flügel", "Wing", DARK, blob("6,14! 2,-8 -12,-14 -32,-8! -20,2 -10,12")),
     Layer("eye", "Auge", "Eye", WHITE, circle(22, 26, 3)),
     Layer("beak", "Schnabel", "Beak", YELLOW, poly([(30, 29.5), (47, 23), (33, 18)], 0.8), beside=True))
make("owl", "Eule", "Owl", "Uhu, Kauz, Nacht, Weisheit", "night, wise, bird",
     Layer("body", "Körper", "Body", BROWN, sym("0,34 16,36 30,48! 33,20 33,-14 22,-38 0,-44")),
     Layer("belly", "Bauch", "Belly", SAND, sym("0,-5 16,-5 21,-19 13,-34 0,-38")),
     Layer("feathers", "Federn", "Feathers", TAN, join([arc_line(x, y, 4.6, 190, 350, 3.4) for x, y in ((-8, -12), (8, -12), (0, -20), (-8, -28), (8, -28))])),
     Layer("eyes", "Augen", "Eyes", WHITE, both(circle(14.5, 17, 11))),
     Layer("pupils", "Pupillen", "Pupils", DARK, both(circle(13.4, 17, 5.4))),
     Layer("beak", "Schnabel", "Beak", ORANGE, poly([(-7, 11), (7, 11), (0, -1)], 1.2), beside=True),
     Layer("feet", "Füße", "Feet", ORANGE, both(ellipse(9, -45, 8, 4)), beside=True))
make("hedgehog", "Igel", "Hedgehog", "Stacheln, Herbst, Garten", "spines, autumn, garden",
     Layer("spines", "Stacheln", "Spines", BROWN, poly([(24, 24), (16, 26), (13, 37), (4, 31), (-3, 40), (-10, 31), (-20, 36), (-23, 25), (-35, 26), (-34, 14), (-46, 11),
                                                      (-40, 1), (-49, -7), (-40, -13), (-44, -24), (-30, -24), (26, -24)], 1)),
     Layer("face", "Gesicht", "Face", SAND, blob("18,22! 30,16 38,0 52,-9 50,-15 36,-24 -26,-26 -30,-20! -8,-17 8,-10 12,6"), beside=True),
     Layer("nose", "Nase", "Nose", DARK, circle(51, -11, 4.4), beside=True),
     Layer("eye", "Auge", "Eye", DARK, circle(33, -1, 3)),
     Layer("ear", "Ohr", "Ear", BROWN, circle(22.5, 9, 4)),
     Layer("feet", "Füße", "Feet", SAND, join(ellipse(-16, -28, 7, 4), ellipse(22, -28, 7, 4))))
make("fox", "Fuchsgesicht", "Fox face", "Fuchs, Wald, schlau", "forest, clever, vixen",
     Layer("head", "Kopf", "Head", ORANGE, sym("0,20 14,22! 35,46! 41,10 34,-8 14,-32 0,-42!")),
     Layer("ears", "Ohren innen", "Inner ears", DARK, both(poly([(22, 24), (31.5, 35), (33.5, 15)], 1))),
     Layer("cheeks", "Wangen", "Cheeks", WHITE, both(blob("50,-2! 24,2 13,-6 4,-22 3,-46! 50,-46!")) & sym("0,20 14,22! 35,46! 41,10 34,-8 14,-32 0,-42!")),
     Layer("eyes", "Augen", "Eyes", DARK, both(ellipse(14, 9, 3.6, 4.6))),
     Layer("nose", "Nase", "Nose", DARK, circle(0, -39, 5.6), beside=True))
make("bear", "Bärengesicht", "Bear face", "Bär, Teddy, Wald", "teddy, forest, grizzly",
     Layer("ears", "Ohren", "Ears", BROWN, both(circle(27, 28, 13))),
     Layer("inner", "Ohren innen", "Inner ears", SAND, both(circle(28, 29, 6.4))),
     Layer("head", "Kopf", "Head", BROWN, sym("0,34 24,30 38,8 34,-18 18,-34 0,-37"), beside=True),
     Layer("muzzle", "Schnauze", "Muzzle", SAND, ellipse(0, -14, 17, 14)),
     Layer("eyes", "Augen", "Eyes", DARK, both(circle(15, 8, 3.6))),
     Layer("nose", "Nase und Mund", "Nose and mouth", DARK, join(ellipse(0, -7, 6.4, 4.4), rect(-1.7, -17, 1.7, -8), arc_line(0, -14.5, 6, 215, 325, 3.4))))
make("elephant", "Elefant", "Elephant", "Rüssel, Zoo, Afrika, Glück", "trunk, zoo, africa",
     Layer("body", "Körper", "Body", GREY, join(blob("-40,14 -26,28 -4,28 14,26 16,-6 14,-38! 0,-38! -1,-20 -12,-20 -20,-20! -21,-38! -36,-38! -37,-14"),
                                              stroke("16,14 32,4 36,-14 40,-26 50,-22", [22, 14, 10, 8]), circle(20, 14, 19), stroke("-38,12 -47,2 -46,-10", [5, 4]))),
     Layer("ear", "Ohr", "Ear", "#7b858f", blob("13,20 3,21 -7,11 -4,-4 6,-9 15,4")),
     Layer("eye", "Auge", "Eye", DARK, circle(26, 18, 2.8)),
     Layer("tusk", "Stoßzahn", "Tusk", WHITE, stroke("29,-3 37,-9 46,-8", [5.4, 3.4]), beside=True))
make("turtle", "Schildkröte", "Turtle", "Panzer, Meer, langsam", "tortoise, shell, sea",
     Layer("limbs", "Kopf und Beine", "Head and legs", LIME, join(blob("26,-10 32,8 42,14 50,4 44,-8 34,-18"), ellipse(-26, -24, 9, 9), ellipse(19, -24, 9, 9), poly([(-32, -9), (-50, -20), (-32, -20)], 1))),
     Layer("shell", "Panzer", "Shell", FIR, blob("-40,-16! -36,8 -18,24 0,26 18,24 34,8 36,-16! 0,-20"), beside=True),
     Layer("plates", "Platten", "Plates", GREEN, join(poly([(-9, 18), (6, 18), (12, 5), (5, -10), (-9, -10), (-15, 5)], 2), poly([(12, 15.5), (22, 9), (28, -1), (17.5, 4)], 1),
                                                 poly([(-15.4, 15.5), (-25, 9), (-31, -1), (-20.5, 4)], 1), poly([(17, 0), (28.4, -5), (30, -11.5), (10, -10.5)], 1), poly([(-20.4, 0), (-31.4, -5), (-33, -11.5), (-13.6, -10.5)], 1))),
     Layer("eye", "Auge", "Eye", DARK, circle(42.5, 5, 2.4)))
make("snail", "Schnecke", "Snail", "Schneckenhaus, langsam, Garten", "shell, slow, garden",
     Layer("body", "Körper", "Body", SAND, join(blob("-48,-36! -34,-29 -14,-20 17,-4 24,13 36,13 44,4 42,-14 32,-32 18,-37"), line([(32, 6), (28, 26)], 3.8), line([(39, 6), (44, 25)], 3.8),
                                              circle(28, 27, 3.2), circle(44, 26, 3.2))),
     Layer("shell", "Haus", "Shell", ORANGE, circle(-8, 0, 28), beside=True),
     Layer("spiral", "Spirale", "Spiral", BROWN, stroke("12,-9 2,-20 -16,-20 -27,-6 -24,10 -8,18 6,10 7,-4 -5,-10 -14,-3 -10,6 -2,4", 4.2)))
make("duck", "Ente", "Duck", "Badeente, Teich, Quietscheente", "rubber duck, pond, bath",
     Layer("body", "Körper", "Body", YELLOW, join(blob("-46,4! -34,0 -20,2 -6,4 12,2 28,-2 34,-18 20,-36 -8,-40 -32,-32 -42,-14"), circle(12, 20, 20))),
     Layer("wing", "Flügel", "Wing", GOLD, blob("8,-8 -2,-24 -20,-24 -32,-10! -18,-8 -8,-6")),
     Layer("beak", "Schnabel", "Beak", ORANGE, blob("29,26! 38,22 48,24! 46,12 28,12!"), beside=True),
     Layer("eye", "Auge", "Eye", DARK, circle(18, 25, 3)))
make("frog", "Frosch", "Frog", "Kröte, Teich, Froschkönig", "toad, pond, prince",
     Layer("head", "Kopf", "Head", GREEN, join(sym("0,14 22,16 41,-4 36,-26 0,-34"), both(circle(20, 20, 14)))),
     Layer("eyes", "Augen", "Eyes", WHITE, both(circle(20, 21, 9.4))),
     Layer("pupils", "Pupillen", "Pupils", DARK, both(circle(20, 21, 4.4))),
     Layer("mouth", "Mund", "Mouth", FIR, join(stroke("-26,-9 -14,-18 0,-21 14,-18 26,-9", 4), both(circle(4.6, 0, 1.9)))),
     Layer("cheeks", "Wangen", "Cheeks", PINK, both(circle(32, -9, 4))))
make("dinosaur", "Dinosaurier", "Dinosaur", "Dino, Urzeit, Langhals", "dino, prehistoric, sauropod",
     Layer("body", "Körper", "Body", LIME, blob("50,38 42,46 30,44 24,30 20,8 6,4 -16,4 -30,-6 -52,-24! -34,-22 -24,-24! -24,-42! -11,-42! -10,-28! 8,-28! 9,-42! 22,-42! 24,-20 33,0 36,22 46,30")),
     Layer("spots", "Flecken", "Spots", GREEN, join(circle(-14, -7, 5), circle(3, -10, 6), circle(-3, 0, 2.6), circle(18, -13, 3.4))),
     Layer("eye", "Auge", "Eye", DARK, circle(40, 39, 2.6)),
     Layer("spikes", "Zacken", "Spikes", GREEN, join([poly([(x - 5, y - 2.4), (x + 5, y + 2.4 * k), (x - 1, y + 8)], 0.8) for x, y, k in ((-25, 0.6, 1.6), (-11, 6, 0.2), (3, 6, 0), )],
                                                poly([(21, 19), (24.5, 31), (15, 27)], 0.8)), beside=True))
make("crab", "Krabbe", "Crab", "Krebs, Strand, Meer, Scheren", "beach, sea, claws",
     Layer("legs", "Beine", "Legs", "#a3222d", both(join(line([(24, -12), (40, -14), (46, -24)], 4.4), line([(22, -20), (34, -26), (38, -35)], 4.4), line([(24, 2), (38, 6), (38, 16)], 5)))),
     Layer("claws", "Scheren", "Claws", RED, both(circle(38, 27, 13) - poly([(37, 26), (33, 46), (50, 42)], 0.5)), beside=True),
     Layer("body", "Körper", "Body", RED, sym("0,12 20,9 31,-6 22,-24 0,-29"), beside=True),
     Layer("stalks", "Stielaugen", "Eyes", WHITE, both(circle(9, 18, 6.4)), beside=True),
     Layer("pupils", "Pupillen", "Pupils", DARK, both(circle(9, 18, 2.8))),
     Layer("mouth", "Mund", "Mouth", WHITE, arc_line(0, -7, 10, 215, 325, 3.8)))
make("octopus", "Oktopus", "Octopus", "Krake, Tintenfisch, Meer, Tentakel", "squid, kraken, sea, tentacles",
     Layer("body", "Körper", "Body", PURPLE, join(sym("0,46 22,40 31,20 27,-2 22,-12 0,-14"), ellipse(0, -14, 9, 8), both(join(
         stroke("20,-4 28,-20 40,-24 46,-14", [11, 9, 7, 5]), stroke("13,-6 20,-26 30,-37 40,-34", [11, 9, 7, 5]), stroke("5,-6 8,-28 14,-42 23,-46", [10, 9, 7, 5]))))),
     Layer("eyes", "Augen", "Eyes", WHITE, both(circle(11, 13, 7.6))),
     Layer("pupils", "Pupillen", "Pupils", DARK, both(circle(10, 12, 3.6))),
     Layer("mouth", "Mund", "Mouth", DARK, arc_line(0, 2, 5, 200, 340, 3.2)))
make("horse", "Pferdekopf", "Horse head", "Pferd, Pony, Reiten, Stall", "pony, riding, stable",
     Layer("head", "Kopf", "Head", BROWN, blob("10,50! 13,38 25,24 38,2 40,-8 32,-15 22,-12 10,2 6,-2 14,-24 18,-46! -34,-46! -32,-14 -20,18 -4,36")),
     Layer("mane", "Mähne", "Mane", DARK, blob("4,45! -10,42 -26,28 -37,4 -44,-34! -30,-28 -22,-8 -12,14 -2,28 8,34!"), beside=True),
     Layer("eye", "Auge", "Eye", DARK, circle(15, 21, 3)),
     Layer("nostril", "Nüster", "Nostril", DARK, circle(32.5, -6, 2.4)))
make("seahorse", "Seepferdchen", "Seahorse", "Meer, Ozean, Unterwasser", "sea, ocean, underwater",
     Layer("fin", "Flosse", "Fin", GOLD, blob("-8,12! -22,16 -28,4 -22,-8 -8,-8!")),
     Layer("body", "Körper", "Body", ORANGE, join(stroke("2,34 -2,16 0,-2 6,-18 2,-36 -10,-42 -18,-34 -12,-26", [17, 24, 26, 18, 10, 8, 6.5, 5]), circle(4, 35, 12), stroke("6,34 18,31 28,28", [12, 8, 7]),
                                             poly([(-4, 44), (-3, 53), (3, 48), (8, 54), (11, 44)], 0.8)), beside=True),
     Layer("rings", "Ringe", "Rings", "#c9601f", join([stroke([(x, y), (x + 4, y - 2), (x + 8, y - 1)], 3.4) for x, y in ((-2, 13), (-1, 4), (1, -5), (3, -14))])),
     Layer("eye", "Auge", "Eye", DARK, circle(7, 37, 2.8)))
