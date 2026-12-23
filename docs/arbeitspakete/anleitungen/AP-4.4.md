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

## Festlegungen aus dem Bau (Teile a bis e)
- **Layout** (`geo/text_layout.h`): Laufweite in mm zwischen den Buchstaben, Zeilenabstand als Vielfaches des Schriftwerts, Biegung in Grad über die längste
  Zeile (positiv = Bogen nach oben, höchstens ±340°). Buchstaben behalten ihre Breite; weitere Zeilen laufen auf konzentrischen Kreisen. Text auf einem Pfad
  (`layOutTextOnPath`) rechnet auf der Linienkette einer Skizzen-Kurve; eine Bedienung dafür gibt es noch nicht.
- **Lage:** `u`, `v` verschieben die Mitte der sichtbaren Schrift gegen die Flächenmitte, `angle` dreht um sie. Beim Anlegen steht der Text aufrecht
  (Wand: nach oben, Deckel: von vorn lesbar), so groß, dass ringsum 2 mm Rand bleiben (wo das nicht geht 0,2 mm).
- **`height` ist immer positiv**, das Wort `mode` sagt die Richtung. Durch die Fläche gezogen oder negativ getippt wechselt `mode`; während eines Zugs zählt die
  Richtung vom Beginn des Zugs.
- **Grenzen:** Der Text muss mit 0,01 mm Abstand ganz in der Fläche liegen (Löcher zählen als Rand). Sonst Meldung mit größter passender Größe oder „In die Mitte
  einpassen“. Gravuren sind höchstens so tief, dass die Wand nicht durchbricht; vorgeschlagen wird Wand minus 0,4 mm.
- **Namen:** `glyph<i>Top` (geprägt), `glyph<i>Floor` (graviert), `glyph<i>Side<k>`; weitere Teile eines Buchstabens (i-Punkt) `glyph<i>p<n>…`; Leerzeichen zählen nicht.
- **Hinweis** unter der Düsenbreite: mittlere Strichbreite = 2 × Fläche / Umfang des dünnsten Buchstabens.
- **Freie Stelle:** Ist in der Flächenmitte kein Platz (Loch in der Mitte), sucht das Anlegen die Stelle mit dem meisten Platz.
- **Zylinder (Teil c):** derselbe Schritt. `u` ist die Bogenlänge auf der Fläche, `v` läuft längs der Achse, `height` radial. Der versteckte Winkel `around` sagt, wo
  `u` = 0 liegt: dort, wo geklickt wurde, sonst vorn. Er hängt am Körper, nicht am Radius: Wird der Zylinder größer, bleibt der Text an seiner Stelle und so groß.
- **Rechnung am Zylinder** (`emboss_round.cpp`): Die Haut des Körpers wird direkt geändert (Rundung entlang der Umrisse geteilt, Wände und Deckel angesetzt), keine
  Booleschen Operationen; nur wo erhabene Buchstaben etwas anderes berühren, vereinigt der Kernel ganze Buchstaben. Danach wird das Volumen gegen die Formel geprüft.
  Liegt eine Ecke genau auf der Naht der Rundung, rückt der Text um etwa ein Hundertstel mm.
- **Grenzen am Zylinder:** Text höchstens einmal herum; erhaben in einer Lochwand höchstens 0,8 × Radius hoch. Kegel, Kugel und Freiform: siehe Teil d.
- **Logos (Teil e):** derselbe Schritt; das Wort `asset` nennt die SVG-Datei im Projekt, dann zählen Text, Schrift, Ausrichtung, Abstände und Biegung nicht.
  `size` ist die Breite dessen, was geprägt wird; die Höhe folgt (`derived.ratio`), verzerrt wird nie. Alles andere (Lage, Zylinder, Grenzen) gilt wie bei Text.
- **Was am Logo Tinte ist** (`io/svg_logo.h`): gefüllte Formen; Weiß (alle Kanäle über 92 %) auf anderem ist Papier und schneidet aus, außer alles ist weiß. Oben
  Liegendes verdeckt. Nur als Linie gezeichnete geschlossene Formen werden gefüllt; Linienbreiten zählen nicht. Offene gefüllte Umrisse schließt eine gerade Linie.
- **Gemeldet, nie still:** geschlossene, gefüllte, sich kreuzende und fehlende Teile (offene Linien, Texte, Bilder) stehen als Hinweis am Schritt. Ohne Fläche,
  unlesbar oder über 3000 Kurvenstücke: Meldung statt Schritt.
- **Schichten:** `fission_features` darf `fission_io` benutzen (nur zum Lesen eingebetteter Dateien). Dateiformat bleibt 11.
- **Aufrecht = 0° (2026-12-23):** Was den Text beim Anlegen aufrecht stellt, steht im versteckten Wert `upright` (Vielfache von 90°), nicht mehr im sichtbaren Winkel.
  Ältere Schritte ohne den Wert bleiben, wie sie sind.
- **Logo austauschen (2026-12-23):** „Andere Datei …“ setzt nur `asset`, ein Undo-Schritt. Die alte Datei verlässt das Projekt, wenn kein anderer Schritt sie braucht.
- **Beliebige Flächen (Teil d):** derselbe Schritt `emboss`; Ziel ist jede Fläche, die weder eben noch zylindrisch ist, und jeder freie Körper. Das Ergebnis ist ein freier Körper.
  Der flache Text wird längs der Normale am angeklickten Punkt auf das Netz gelegt (`geo::InkSurface`), die Höhe zählt längs der geglätteten Flächennormale (Kanten über
  40° bleiben Kanten). `u` und `v` zählen in der Ebene am angeklickten Punkt.
- **Grenze in Teil d:** Der Text bleibt auf dem zusammenhängenden Stück, das höchstens 60° aus der Projektionsrichtung kippt, und läuft nicht über scharfe Kanten (über 40°). Sonst gelten dieselben Meldungen wie auf ebenen
  Flächen („size“, „outside“, „height“) mit passendem Wert per Klick.
- **Lage in Teil d:** versteckte Werte `spot…`: Ort als Anteil am Hüllquader, Normale und Schreibrichtung, alles in der Drehung des Körpers. Eine Fläche eines präzisen Körpers
  findet der Verweis. Ein freier Körper hat keine Namen: Liegt die Oberfläche dort mehr als 0,05 mm oder 3° anders, „braucht Hilfe“ der Schritt, und „An die nächste Stelle
  setzen“ legt den Text mit einem Klick neu auf.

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

## Teil 4.4e – SVG-Logos
Gleiche Wege mit SVG-Konturen (nanosvg ist eingebunden; Kurven → Profile). Ungültige/offene Pfade → Meldung.

## Abnahme
Kriterium (Kugel und Becher) als Tests + Bild. So probierst du es aus: Becher (Röhre), Deko ▸ Prägen, „2026“ auf die Außenseite → präzise; Kugel ▸
Gravieren „2026“.

## Nicht tun
Keine Schriften ohne OFL. Keine Prägung auf Freiform-Flächen als präzise Geometrie (nur Netz).
