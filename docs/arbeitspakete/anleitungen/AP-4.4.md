# AP-4.4 Text und Logos: Prägen und Gravieren

**Größe:** L, Teile a–d · **Phasendatei:** AP-4.4

## Ziel
Text (und SVG-Logos) **erhaben prägen** oder **vertieft gravieren**: auf ebenen Flächen präzise; auf Zylindern präzise über Abwicklung; auf beliebigen
Flächen über Netz-Projektion. Text auf Pfad und Kreisbogen, mehrere Zeilen, Ausrichtung, Laufweite, Fett/Kursiv. Mitgelieferte, gut druckbare freie
Schriften, darunter eine mit Stegen für Schablonen. „2026“ auf einer Kugel graviert (Ablauf C) und auf einem Becher präzise geprägt.

## Voraussetzungen
AP-1.5 (Text-Form), AP-4.1 (Netze für beliebige Flächen), AP-2.1 (Pfade aus Skizzen), AP-2.10 (Fläche als Verweis).

## Vorher lesen
`docs/02-ux-konzept.md` §12 (Prägen/Gravieren), §15 A Schritt 4, C Schritt 4; `src/geometry/occt/src/text.cpp`, `fonts.cpp` (Text-Konturen gibt es),
`docs/03-architektur.md` §8 (Inhalte nur OFL/CC0/CC-BY).

## Zerlegung (2026-12-03)
Reihenfolge a → b → c; d nach AP-4.1b; e (SVG) nach b. Jeder Teil ein PR.
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | Text-Layout (Zeilen, Ausrichtung, Laufweite, Pfad/Kreisbogen), reine Rechnung | M |
| **b** | `emboss` auf ebenen Flächen (präzise), Namen, Golden „LENA“ | M |
| **c** | Zylinder per Abwicklung (präzise), Golden „I“, Ablauf Becher | M |
| **d** | Beliebige Flächen per Netz-Projektion, Ablauf Kugel | M |
| **e** | SVG-Logos als Prägen/Gravieren, Meldungen für offene Pfade | S |
| **f** | Mitgelieferte Schriften (Dateien, Lizenzen, `THIRD_PARTY_NOTICES.md`), Auswahl in der Oberfläche | S |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 entschieden (Orchestrierung):** vier freie Schriften zusätzlich zu den vorhandenen: **Archivo Black** (fette Grotesk), **Nunito** (rund), **Stardos Stencil**
   (Schablone mit Stegen), **Dancing Script** (verbundene Schreibschrift); alle SIL OFL 1.1, Lizenztexte neben den Dateien. Fällt eine Datei bei der Lizenzprüfung durch
   (Reserved Font Name beachten), wird sie ersetzt; die Auswahl ist keine Produktzusage.
2. **Haltepunkt 2 bestätigt:** eigener Feature-Typ `emboss` (Eingang Ziel-Körper, Verweis Fläche, Wörter `text`/`font`/`mode` emboss|engrave, Werte Höhe/Tiefe, Größe, u, v, Winkel,
   Laufweite, Zeilenabstand); die Form „Text“ (AP-1.5) bleibt für frei stehende Schrift.
3. **Gravurtiefe** auf Netzen wird entlang der Flächennormale gemessen (Test: Abweichung ≤ 0,05 mm); Standardtiefe 0,4 mm (Düse), Hinweis bei Details unter der Düse.
4. Ein Körper, der durch Prägen frei wird (Fall d), trägt das Badge; Fälle b, c bleiben präzise.

## Haltepunkte
1. **Schriften:** Vorschlag 3–5 OFL-Schriften mit guter Druckbarkeit (z. B. eine fette Grotesk, eine runde, eine Schablonenschrift mit Stegen,
   eine Schreibschrift mit verbundenen Buchstaben). Auswahl vom Maintainer bestätigen lassen; Lizenzdateien mitliefern, `THIRD_PARTY_NOTICES.md`.
2. **Prägen auf einen vorhandenen Text-Körper oder eigener Schritt?** Empfehlung: eigener Feature-Typ `emboss` (Eingang Ziel-Körper, Wörter Text/Schrift,
   Verweis Fläche, Werte Höhe/Tiefe, Größe, Lage auf der Fläche (u, v, Winkel)); die bisherige Form „Text“ bleibt für frei stehende Schrift.

## Teil 4.4a – Text-Layout
Zeilen, Ausrichtung (links/mitte/rechts), Laufweite, Zeilenabstand; Text auf Pfad (Skizzen-Kurve) und Kreisbogen: Glyphen entlang der Kurve platzieren
(Position + Tangentenwinkel je Glyphe). Reine Rechnung in der GAL, getestet mit Zahlen.

## Teil 4.4b – Ebene Flächen (präzise)
Glyphen-Profile auf der Fläche (Ebenen-Koordinaten wie Skizze), `extrude` + `combine` (merge = prägen, subtract = gravieren). Namen `F<n>/emboss/glyph<i>Top`
usw. (färbbar, AP-3.4). Golden: „LENA“ 1,5 mm auf Platte (Volumen = Platte + Glyphenfläche × Höhe).

## Teil 4.4c – Zylinder (präzise)
Abwicklung: Glyphen-Konturen in (Winkel, Höhe) umrechnen und auf die Zylinderfläche wickeln (OCCT: Kurven auf Fläche, `BRepBuilderAPI_MakeFace` auf
Zylinderfläche, dann radial prismatisch nach außen/innen); Golden mit Volumen-Formel für einfache Glyphe („I“). Ablauf: „2026“ auf Becher.

## Teil 4.4d – Beliebige Flächen (Netz)
Glyphen als Höhenfeld projizieren (Strahlen von der Textebene auf die Fläche), Ziel wird frei (Badge). Ablauf C Schritt 4 (Kugel) als Test:
wasserdicht, Gravurtiefe gemessen.

## SVG-Logos
Gleiche Wege mit SVG-Konturen (nanosvg ist eingebunden; Kurven → Profile). Ungültige/offene Pfade → Meldung.

## Abnahme
Kriterium (Kugel und Becher) als Tests + Bild. So probierst du es aus: Becher (Röhre), Deko ▸ Prägen, „2026“ auf die Außenseite → präzise; Kugel ▸
Gravieren „2026“.

## Nicht tun
Keine Schriften ohne OFL. Keine Prägung auf Freiform-Flächen als präzise Geometrie (nur Netz).
