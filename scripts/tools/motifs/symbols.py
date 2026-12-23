# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Symbols."""

from .curves import (around, arc_line, blob, both, circle, drop, ellipse, heart, join, line, poly, rect, regular, ring,
                     sector, star, stroke, sym)
from .model import (BLUE, BROWN, DARK, GOLD, GREEN, GREY, LIME, NAVY, ORANGE, PINK, PURPLE, RED, SAND, SKY, TAN, WHITE,
                    YELLOW, Layer, motif)


def make(*given):
    motif(given[0], "symbols", *given[1:])


make("anchor", "Anker", "Anchor", "Meer, Schiff, Hafen, maritim", "sea, ship, harbour, nautical",
     Layer("anchor", "Anker", "Anchor", NAVY, join(ring(0, 39, 10, 5), rect(-3.4, -40, 3.4, 31), line([(-17, 21), (17, 21)], 6.4),
                                             arc_line(0, -8, 34, 200, 340, 7), both(poly([(43.3, -23.7), (38.5, -1.6), (20.7, -15.5)], 1)), poly([(-8, -39), (8, -39), (0, -49)], 1))))
make("house", "Haus", "House", "Zuhause, Einzug, Richtfest, Heim", "home, new home, moving in",
     Layer("walls", "Haus", "Walls", SAND, join(rect(-32, -42, 32, 6), poly([(-36, 2), (0, 36), (36, 2)]))),
     Layer("roof", "Dach", "Roof", RED, join(line([(-43, 0), (0, 41), (43, 0)], 9), poly([(18, 24), (29, 14), (29, 40), (18, 40)], 1)), beside=True),
     Layer("door", "Tür", "Door", BROWN, rect(-8, -42, 8, -14, 2)),
     Layer("windows", "Fenster", "Windows", SKY, join(both(rect(14, -20, 26, -7, 1)), circle(0, 12, 6.4))),
     Layer("knob", "Klinke", "Knob", GOLD, circle(3.8, -29, 1.9)))
make("music-note", "Musiknote", "Music note", "Noten, Musik, Lied, Achtel", "music, song, quaver, melody",
     Layer("note", "Note", "Note", DARK, join(ellipse(-24, -33, 14, 10.4, 20), ellipse(22, -25, 14, 10.4, 20), rect(-17, -30, -10.4, 36), rect(29, -22, 35.6, 44),
                                        poly([(-17, 34), (35.6, 48), (35.6, 32), (-17, 18)], 1))))
make("guitar", "Gitarre", "Guitar", "Musik, Instrument, Lagerfeuer", "music, instrument, campfire",
     Layer("neck", "Hals", "Neck", BROWN, join(rect(-3.6, -6, 3.6, 38), rect(-7, 34, 7, 52, 2.4))),
     Layer("body", "Körper", "Body", TAN, sym("0,10 13,9 18,0 14,-9 19,-20 24,-34 14,-48 0,-51"), beside=True),
     Layer("hole", "Schallloch", "Sound hole", DARK, circle(0, -14, 7.4)),
     Layer("bridge", "Steg", "Bridge", DARK, rect(-9, -38, 9, -33, 1.5)))
make("lightning", "Blitz", "Lightning bolt", "Strom, Energie, Gewitter, Achtung", "power, energy, storm, electricity",
     Layer("bolt", "Blitz", "Bolt", YELLOW, poly([(6, 50), (-27, -6), (-4, -6), (-12, -50), (27, 12), (4, 12), (20, 50)], 1.5)))
make("smiley", "Smiley", "Smiley", "Lächeln, fröhlich, Gesicht, Gute Laune", "smile, happy, face, cheerful",
     Layer("face", "Gesicht", "Face", YELLOW, circle(0, 0, 48)),
     Layer("features", "Augen und Mund", "Eyes and mouth", DARK, join(both(ellipse(16, 14, 5, 8)), arc_line(0, 2, 28, 205, 335, 6.4))))
make("coffee", "Kaffeetasse", "Coffee cup", "Kaffee, Tee, Küche, Pause", "tea, kitchen, break, mug",
     Layer("steam", "Dampf", "Steam", GREY, join([stroke([(x, 20), (x + 5, 28), (x - 3, 36), (x + 2, 44)], 4.4) for x in (-19, -4, 11)])),
     Layer("cup", "Tasse", "Cup", BLUE, join(sym("0,13 32,13! 29,-12 17,-30! 0,-31").move(-5, 0), arc_line(24, -3, 12.4, -100, 100, 6))),
     Layer("heart", "Herz", "Heart", WHITE, heart(-5, -6, 20)),
     Layer("saucer", "Untertasse", "Saucer", NAVY, blob("-44,-29.5! 34,-29.5! 24,-41 -5,-43 -34,-41"), beside=True))
make("book", "Offenes Buch", "Open book", "Buch, Lesen, Schule, Bibliothek", "reading, school, library, story",
     Layer("cover", "Einband", "Cover", RED, both(blob("0,-34! 24,-29 50,-32! 50,20! 24,24 0,18!"))),
     Layer("pages", "Seiten", "Pages", WHITE, both(blob("2,-27! 22,-22 45,-25! 45,27! 22,31 2,25!")), beside=True),
     Layer("lines", "Zeilen", "Lines", GREY, both(join([stroke([(9, y), (22, y + 3), (38, y + 1.4)], 3.4) for y in (16, 7, -2, -11)]))))
gear = around(poly([(-7.4, 34), (7.4, 34), (5.4, 48), (-5.4, 48)], 1), 10)
make("gear", "Zahnrad", "Gear", "Technik, Werkstatt, Getriebe, Einstellungen", "cog, workshop, machine, settings",
     Layer("gear", "Zahnrad", "Gear", GREY, join(circle(0, 0, 38), gear) - join(circle(0, 0, 10), around(circle(0, 23, 7), 6))))
make("light-bulb", "Glühbirne", "Light bulb", "Idee, Licht, Lampe, Einfall", "idea, light, lamp, inspiration",
     Layer("base", "Fassung", "Base", GREY, join(rect(-12, -34, 12, -20, 1), rect(-10, -43, 10, -37.5, 2), rect(-6, -40, 6, -30), rect(-5, -50, 5, -40, 3))),
     Layer("bulb", "Birne", "Bulb", YELLOW, sym("0,46 20,40 31,20 27,2 14,-12 12,-24! 0,-24"), beside=True),
     Layer("filament", "Glühfaden", "Filament", ORANGE, join(line([(-5, -30), (-9, 9), (0, 1), (9, 9), (5, -30)], 3.6)) & sym("0,46 20,40 31,20 27,2 14,-12 12,-24! 0,-24")))
make("sailboat", "Segelboot", "Sailing boat", "Schiff, Meer, Urlaub, Segeln", "ship, sea, holiday, sailing",
     Layer("mast", "Mast", "Mast", BROWN, rect(-2.2, -20, 2.2, 48, 1)),
     Layer("sails", "Segel", "Sails", WHITE, join(blob("6,44! 24,18 34,-12! 6,-12!"), blob("-6,36! -18,12 -28,-12! -6,-12!"))),
     Layer("hull", "Rumpf", "Hull", RED, blob("-40,-18! 44,-18! 34,-34 24,-38! -24,-38! -34,-32"), beside=True),
     Layer("waves", "Wellen", "Waves", BLUE, stroke([(x, -49 + (3 if i % 2 else -3)) for i, x in enumerate(range(-48, 49, 12))], 5), beside=True))
make("camera", "Kamera", "Camera", "Foto, Fotografieren, Erinnerung", "photo, photography, memories",
     Layer("body", "Gehäuse", "Body", DARK, join(rect(-48, -32, 48, 22, 6), poly([(-18, 18), (18, 18), (12, 33), (-12, 33)], 2), rect(26, 20, 40, 27, 1.5))),
     Layer("band", "Belederung", "Grip", RED, rect(-48, -16, 48, 8)),
     Layer("lens", "Objektiv", "Lens", WHITE, circle(0, -4, 21)),
     Layer("glass", "Linse", "Glass", BLUE, circle(0, -4, 15)),
     Layer("shine", "Glanz", "Shine", WHITE, circle(-5, 1, 3.6)),
     Layer("flash", "Blitz", "Flash", YELLOW, rect(-6, 23, 6, 28.4, 1)))
make("bicycle", "Fahrrad", "Bicycle", "Rad, Radfahren, Tour, Sport", "bike, cycling, tour, sport",
     Layer("wheels", "Räder", "Wheels", DARK, both(ring(29, -14, 20, 15.6))),
     Layer("frame", "Rahmen", "Frame", RED, join(line([(-29, -14), (-12, 16), (18, 16), (-3, -14), (-29, -14)], 4.4), line([(-3, -14), (-15, 24)], 4.4), line([(29, -14), (16, 27)], 4.4)), beside=True),
     Layer("saddle", "Sattel und Lenker", "Saddle and handlebar", BROWN, join(line([(-23, 26), (-9, 26)], 5.4), stroke("15,29 23,31 27,25", 5)), beside=True))
make("car", "Auto", "Car", "Fahrzeug, Käfer, Führerschein, Kinder", "vehicle, driving licence, kids",
     Layer("body", "Karosserie", "Body", RED, blob("-47,-16! -48,-2 -38,4 -29,6! -20,24 -10,28 10,28 20,22 30,6! 44,3 48,-6 47,-16!")),
     Layer("windows", "Fenster", "Windows", SKY, join(blob("-22,7! -15,20 -8,23 -2,23! -2,7!"), blob("3,7! 3,23! 9,23 16,18 22,7!"))),
     Layer("tyres", "Reifen", "Tyres", DARK, both(circle(26, -16, 12.5)), beside=True),
     Layer("hubs", "Felgen", "Hubs", WHITE, both(circle(26, -16, 5.4))),
     Layer("light", "Scheinwerfer", "Headlight", YELLOW, circle(42, -4, 3.2)))
puzzle = join(rect(-32, -32, 26, 26, 2), circle(-3, 34, 10), circle(34, -3, 10), rect(-8, 24, 2, 30), rect(24, -8, 30, 2)) - join(circle(-3, -25, 10), rect(-8, -34, 2, -28), circle(-25, -3, 10), rect(-34, -8, -28, 2))
make("puzzle", "Puzzleteil", "Puzzle piece", "Spiel, Zusammenhalt, Teil", "jigsaw, game, togetherness",
     Layer("piece", "Teil", "Piece", BLUE, puzzle))
make("yin-yang", "Yin und Yang", "Yin and yang", "Gleichgewicht, Harmonie, Meditation", "balance, harmony, meditation",
     Layer("light", "Helle Hälfte", "Light half", WHITE, circle(0, 0, 46)),
     Layer("dark", "Dunkle Hälfte und Rand", "Dark half and rim", DARK, join(ring(0, 0, 46, 42), (((circle(0, 0, 44) & rect(-60, -60, 0, 60)) | circle(0, 21.2, 21.2)) - circle(0, -21.2, 21.2))) - circle(0, 21.2, 6)),
     Layer("dot", "Dunkler Punkt", "Dark dot", DARK, circle(0, -21.2, 6)))
make("peace", "Friedenszeichen", "Peace sign", "Frieden, Hippie, Sechziger", "hippie, sixties, love",
     Layer("sign", "Zeichen", "Sign", PURPLE, join(ring(0, 0, 47, 38), rect(-4, -42, 4, 42), both(line([(0, 0), (29, -30)], 8, "flat")))))
make("wrench", "Werkzeug", "Tools", "Schraubenschlüssel, Hammer, Werkstatt, Handwerker", "spanner, hammer, workshop, craft",
     Layer("spanner", "Schraubenschlüssel", "Spanner", GREY, (join(rect(-5, -44, 5, 26, 5), circle(0, 32, 14)) - poly([(-6, 50), (-6, 32), (0, 28), (6, 32), (6, 50)], 0.5)).turn(45)),
     Layer("handle", "Hammerstiel", "Hammer handle", TAN, rect(-4.4, -46, 4.4, 26, 3).turn(-45), beside=True),
     Layer("hammer", "Hammerkopf", "Hammer head", DARK, blob("-16,38! 8,38! 20,34 24,24! 8,24! -16,24!").turn(-45), beside=True))
make("graduation", "Doktorhut", "Graduation cap", "Abitur, Abschluss, Studium, Schule", "graduate, degree, university, school",
     Layer("cap", "Kappe", "Cap", NAVY, blob("-24,6! 24,6! 24,-20! 12,-27 0,-28 -12,-27 -24,-20!")),
     Layer("board", "Deckel", "Board", DARK, poly([(0, 34), (50, 12), (0, -10), (-50, 12)], 1.5), beside=True),
     Layer("tassel", "Quaste", "Tassel", GOLD, join(line([(0, 12), (37, 5), (37, -18)], 3.8), poly([(33, -14), (41, -14), (43.5, -34), (30.5, -34)], 1.5), circle(0, 12, 4)), beside=True))
make("trophy", "Pokal", "Trophy", "Sieger, Gewinner, Turnier, Meister", "winner, champion, cup, tournament",
     Layer("handles", "Henkel", "Handles", "#b98417", both(stroke("22,34 40,34 40,14 18,2", 6))),
     Layer("cup", "Pokal", "Cup", GOLD, join(sym("0,44 28,44! 27,18 14,-2 5,-8! 5,-24! 0,-24"), rect(-16, -30, 16, -22, 2)), beside=True),
     Layer("base", "Sockel", "Base", BROWN, rect(-24, -46, 24, -30, 2), beside=True),
     Layer("star", "Stern", "Star", WHITE, star(0, 23, 5, 12, 5.6, tip=1)))
make("game-controller", "Gamepad", "Game controller", "Spielen, Konsole, Zocken, Joystick", "gaming, console, joystick, play",
     Layer("body", "Gamepad", "Body", DARK, sym("0,18 16,20 32,24 44,10 50,-18 42,-30 30,-22 18,-10 0,-9")),
     Layer("cross", "Steuerkreuz", "D-pad", WHITE, join(rect(-32, 4, -16, 9, 0.6), rect(-26.5, -1.5, -21.5, 14.5, 0.6))),
     Layer("red", "Rote Tasten", "Red buttons", RED, join(circle(31, 6.5, 3.4), circle(24, -0.6, 3.4))),
     Layer("yellow", "Gelbe Tasten", "Yellow buttons", YELLOW, join(circle(24, 13.6, 3.4), circle(17, 6.5, 3.4))))
make("football", "Fußball", "Football", "Ball, Sport, Verein, Tor", "soccer, ball, sport, goal",
     Layer("ball", "Ball", "Ball", WHITE, circle(0, 0, 46)),
     Layer("pattern", "Felder und Nähte", "Panels and seams", DARK, join(ring(0, 0, 46, 42.4), regular(0, 0, 5, 16, 90, 1), around(line([(0, 14), (0, 32)], 3.8, "flat"), 5),
                                                         around(poly([(-13, 60), (-13, 37), (0, 29), (13, 37), (13, 60)], 1), 5), around(line([(13, 37), (31.2, 23.8)], 3.8), 5)) & circle(0, 0, 46)))
make("treasure-chest", "Schatztruhe", "Treasure chest", "Pirat, Schatz, Gold, Kindergeburtstag", "pirate, treasure, gold, kids party",
     Layer("chest", "Truhe", "Chest", BROWN, join(rect(-42, -34, 42, 4, 2), blob("-42,8! 42,8! 41,26 28,34 -28,34 -41,26"))),
     Layer("gold", "Gold", "Gold", YELLOW, rect(-42, 3, 42, 9)),
     Layer("bands", "Beschläge", "Fittings", GOLD, (both(rect(24, -40, 32, 40)) & join(rect(-42, -34, 42, 3, 2), blob("-42,9! 42,9! 41,26 28,34 -28,34 -41,26")))),
     Layer("lock", "Schloss", "Lock", GREY, rect(-9, -13, 9, 11, 3), beside=True),
     Layer("keyhole", "Schlüsselloch", "Keyhole", DARK, join(circle(0, 2, 3), rect(-1.7, -7, 1.7, 1))))
