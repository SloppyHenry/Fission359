# AP-4.8 Generatoren („Zauberformen“)

**Größe:** L · **Phasendatei:** AP-4.8 · **Stand 2026-12-22:** Teile a–e, g und h gebaut, f und i offen

## Ziel
Ein Generator ist ein parametrisches Feature mit Konfigurator-Panel und Live-Vorschau-Galerie, das in Sekunden etwas Schönes und Druckbares macht:
**Stern**, **Schneeflocke** (zufällig mit Seed, symmetrisch), **Christbaumkugel** (mit Aufhänger, in zwei Hälften teilbar), **Vase** (Profilkurve +
Drehung + Muster, vasenmodus-tauglich), **Namensschild**, **Zahnrad** (Evolvente, Modul, Zähnezahl – funktional!), **Kette/Glieder**, **Box mit Deckel**.
Ein Würfel-Knopf „Überrasch mich“. Jeder Generator ist über den ganzen Parameterbereich druckbar (Property-Tests).

## Voraussetzungen
AP-2.9 (Konfigurator, Maße mit min/max), AP-4.1 (für freie Ergebnisse), AP-4.3 (Vase: Verdrehen), AP-3.3 (Box mit Deckel: Spiel).

## Vorher lesen
`docs/02-ux-konzept.md` §15 C Schritt 1 (Stern-Generator: Zacken 8, Außen-Ø 70, Innen-Ø 35, Höhe 6, „Spitzen zulaufend“); `docs/07-baukaesten.md` (Baukästen
nutzen Generatoren); `src/features/src/shapes.cpp` (Stern als Grundform gibt es: Generator erweitert ihn).

## Zerlegung (2026-12-03)
Ein Teil-PR je Generator nach dem gemeinsamen Gerüst; AP-4.8 beginnt erst, wenn AP-2.9 steht.
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | Gerüst `GeneratorType` (Grenzen, `randomize`, `galleryVariants`), Panel mit Reglern, Galerie, Würfel-Knopf, Property-Test-Fassung | M |
| **b** | Stern (Ablauf C Schritt 1) | S |
| **c** | Zahnrad (Evolvente) | M |
| **d** | Box mit Deckel (nutzt `fit`) | S |
| **e** | Vase (Spline-Profil, Querschnitt, Verdrehen; Vasenmodus-Prüfung) | M |
| **f** | Namensschild (Text aus AP-4.4) | S |
| **g** | Christbaumkugel | M |
| **h** | Schneeflocke (Seed, 6-fach) | M |
| **i** | Kette (Print-in-Place) | M |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 bestätigt:** ein Feature-Typ je Generator, Grenzen je Wert im Typ, Galerie mit 6 Varianten (Seed/Werte variiert, Vorschau im Hintergrund).
2. **Haltepunkt 2 bestätigt und genauer:** Modul-Reihe 0,5; 0,75; 1; 1,25; 1,5; 2; 2,5; 3; Zähnezahl 8–100; Eingriffswinkel 20°; keine Profilverschiebung; Zahnlückenspiel aus dem Profil
   (`clearance`); Teilkreis = Modul × Zähne wird als Golden-Test geprüft.
3. **Property-Tests:** je Generator 100 Zufallswerte mit festem Start-Seed (ein Fehlschlag nennt Seed und Werte); geprüft werden gültig, wasserdicht (Manifold) und Druckcheck ohne rote Funde mit dem
   generischen Profil; bestanden wird nur über die Grenzen im Typ (keine Ausnahmeliste).
4. Würfeln wählt nur innerhalb der Grenzen und ist ein Command (Undo bringt die alten Werte zurück).
5. Print-in-Place (Kette): Abstand zwischen Gliedern ≥ Spiel des Profils (Standard 0,2 mm); der Druckcheck-Fund „Kante-an-Kante“ ist hier erlaubt.

## Stand (2026-12-22)
**Einen Generator hinzufügen:** Klasse von `core::GeneratorType` (`src/core/include/fission/core/generator.h`) in `src/features/src/`, in `builtin.cpp`
anmelden; Eintrag in `GeneratorCatalog.qml` (Name, Tooltip, Hinweis, Synonyme: damit steht er in der Palette „Deko“ und in der Befehlssuche); Namen der Werte in
`valueLabel` und Symbol in `recipeIcon` (`Main.qml`); Satz in `RecipeSentences.qml`; Farbe in `shape_previews.cpp`; Test
`checkGenerator("<typ>")` (`tests/unit/features/generator_checks.h`); Testdatei in `tests/fixtures/files/`. Regler, Galerie, Würfel und die Meldung
„liegt zwischen … und …“ kommen aus dem Gerüst.

6. **Grenzen hängen voneinander ab:** `limits(params)` wird mit den aktuellen Werten gefragt (Innen-Ø kleiner als Außen-Ø). Die Reihenfolge der Liste ist die Reihenfolge
   im Panel; ein Wert darf nur von weiter vorn stehenden abhängen, sonst passt das Würfeln nicht.
7. **Würfeln** (`RandomRange::nice`) bleibt in einem engeren, gefälligen Bereich mit runden Zahlen; Werte mit `rolls = false` (Spiel) fasst es nur an, wenn sie
   sonst nicht mehr passen. Der Property-Test (`RandomRange::full`) nutzt den ganzen Bereich.
8. **Stern:** eigener Typ `starGenerator`, in der Oberfläche „Zierstern“, damit er neben der Grundform „Stern“ erkennbar ist. Der Außen-Ø wird über die gerundeten
   Spitzen genau eingehalten. Grate schärfer als ein rechter Winkel und Kerben ohne Fleisch sind durch die Grenzen ausgeschlossen.
9. **Zahnrad:** Typ `gear`. Das Spiel gilt je Zahnpaar, jedes Rad gibt die Hälfte. Zahnfuß ist die Bahn der Zahnstangen-Ecke (echter Unterschnitt bei wenigen
   Zähnen). Die Nabe begrenzt die Bohrung (0,8 mm Wand). Zahnspitzen schmaler als 0,45 mm werden gekürzt (vor allem bei Modul 0,5). Das Rad passt auf ein 250-mm-Bett: bei Modul 3 höchstens 81 Zähne.
10. **Mehrere Körper:** `newBodies()` ist fest je Typ (Box: Box und Deckel, Kugel: zwei Hälften), nie von einem Wert abhängig. Beim Einfügen bekommt jeder Körper
   einen eigenen Schritt `place` wie nach dem Teilen; „Maße ändern“ im Panel führt von dort zurück zum Generator. Grenze: `place` dreht nicht, gedreht wird das Paar.
   Jeder Teil ist einzeln verschiebbar. Das Spiel ist bei beiden ein eintippbarer Wert „Spiel“ (`clearance`, mm je Seite, 0–0,5; bei dünner Schiebedeckel-Wand weniger).
   Voreinstellung ist das Spiel des gewählten Druckerprofils, im generischen Profil 0,2 mm. „einrasten“ nimmt es einfach, „lose“ doppelt (`fit_tables.h`).
11. **Box mit Deckel:** Typ `boxWithLid`, Außenmaße ohne Deckel. Steckdeckel mit Spiel „einrasten“, liegt mit dem Rand nach oben; Schiebedeckel mit Spiel „lose“,
   vorn offen, dort eckige Ecken.
12. **Vase:** Typ `vase`, vier Breiten (Fuß, Bauch bei 40 %, Hals bei 78 %, Rand der Höhe) mit weichem Verlauf ohne Überschwingen. Eine Breite darf sich nur so weit von der
   vorigen entfernen, dass keine flachen Dächer entstehen; Drehung höchstens so, dass Kanten 45° neigen. „Hohl“ aus = voller Körper für den Vasenmodus des Slicers.
13. **Christbaumkugel:** Typ `bauble`, immer zwei Hälften mit der offenen Seite nach unten; Steckrand 2 mm hoch, halbe Wandstärke, Spiel „einrasten“.
14. **Schneeflocke:** Typ `snowflake`. Der Umriss wird direkt berechnet, ohne Vereinigung; Äste und Zweige halten Abstand durch ihre Längen. Die Anzahl gezogener Zufallszahlen
   je Ast ist fest: dieselbe Muster-Nummer bleibt dieselbe Flocke. Wer das ändert, erhöht `version()`.

## Haltepunkte
1. **Generator = ein Feature-Typ je Generator** (Empfehlung), mit Grenzen je Wert (min/max) im Typ; Galerie zeigt 6 Varianten (Seed/Werte variiert).
   Bestätigen.
2. **Zahnrad-Norm:** Modul-Reihe 0,5–3, Eingriffswinkel 20°, Spiel aus Profil; Profilverschiebung nein (einfach halten). Bestätigen.

## Schritte (je Generator ein Teil-PR, Reihenfolge: Stern, Zahnrad, Box, Vase, Namensschild, Kugel, Schneeflocke, Kette)
1. Gemeinsames Gerüst: `GeneratorType : FeatureType` mit `parameters()` inkl. Grenzen, `randomize(seed)` (für Würfeln), `galleryVariants()`.
   Panel: Regler je Wert (aus den Grenzen), Galerie-Kacheln (Offscreen-Vorschau im Hintergrund, Platzhalter zuerst).
2. Je Generator Geometrie:
   - Stern: Zacken, Außen-/Innen-Ø, Höhe, „Spitzen zulaufend“ (Pyramiden-Zacken = Loft zur Mitte), Rundung der Spitzen.
   - Zahnrad: Evolventenprofil (Formeln mit Quelle im Kommentar), Bohrung, Nabe; Golden: Teilkreis = Modul × Zähne.
   - Box mit Deckel: Außenmaße, Wand, Ecken, Deckelart (Steck/Schiebe) mit `fit` (AP-3.3).
   - Vase: Profilkurve aus 3–5 Stützpunkten (Spline), Querschnitt (Kreis/Polygon/Stern), Verdrehen; Prüfung Vasenmodus (eine Wand, keine Inseln, keine
     waagerechten Dächer).
   - Namensschild: Platte + Text (AP-4.4) + Loch/Öse, Text passt sich ein.
   - Christbaumkugel: Hohlkugel, Aufhänger, Teilung in Hälften mit Steckrand.
   - Schneeflocke: 6-fach symmetrisch, Äste nach Regeln mit Seed (L-System-artig), Stegbreite ≥ Mindestwand.
   - Kette: n Glieder ineinander (Print-in-Place, Abstand ≥ Spiel).
3. Property-Tests: je Generator 100 zufällige Werte im erlaubten Bereich → gültig, wasserdicht, Druckcheck ohne rote Funde (Akzeptanzkriterium).
4. Regel 10 je Generator; Rezeptsatz; Meldungen.

## Abnahme
Ablauf C Schritt 1 als UI-Test. So probierst du es aus: Deko ▸ Generatoren ▸ Stern, Zacken 8 → Galerie zeigt Varianten; Würfeln. Zahnrad 20 Zähne Modul 1.

## Nicht tun
Keine Generatoren, die nur mit neuer Bibliothek gehen. Keine starren Vorlagen (alles bleibt Werte im Rezept).
