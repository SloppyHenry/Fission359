# AP-4.5 SVG-, DXF- und Bild-Import für Konturen, Ausstechformen

**Größe:** M · **Phasendatei:** AP-4.5

## Ziel
SVG/DXF werden zu Skizzen (Kurven bleiben Kurven), beim Import auf ein Zielmaß skaliert. **Bild nachzeichnen**: eine Schwarz-Weiß-Zeichnung (auch ein
Foto einer Kinderzeichnung) wird zur Kontur. **Ausstechform-Generator**: Kontur → dünne hohe Schneide + breite flache Griffkante, Wandstärke aus dem
Profil. Von der Kinderzeichnung zur Ausstechform in unter 2 Minuten.

## Voraussetzungen
AP-2.1 (Skizzen). Ausstechform: AP-2.3 (Ziehen), AP-3.1 (Mindestwand).

## Vorher lesen
`docs/03-architektur.md` §7, §8 (nanosvg, stb_image), Backlog B-17 (Nachzeichnen in Skizzen: verwandt, nicht hier).

## Zerlegung (2026-12-03)
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | SVG → Skizze (Béziers → Splines/Linien/Bögen, Zielbreite, Einheiten), Import-Karte | M |
| **b** | DXF-Leser (LINE, ARC, CIRCLE, LWPOLYLINE, SPLINE) | S |
| **c** | Bild nachzeichnen: Otsu, Schwelle, Marching Squares, Glättung, Kurven-Anpassung; Vergleich mit potrace an 10 Bildern (Bericht, Entscheidung per ADR) | M |
| **d** | Ausstechform-Generator `cookieCutter`, Meldungen, Zeit-Ablauf < 2 min | M |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 entschieden:** eigene Umsetzung; potrace wird **nur offline als Vergleichsmaß** benutzt (nicht eingebunden, nicht ausgeliefert). Gleichwertig heißt: mittlere
   Flächenabweichung der Konturen ≤ 2 % und höchstens 1,5-fache Zahl an Stützpunkten. Wird das verfehlt, kommt ein ADR „potrace einbinden“ mit Lizenzprüfung (GPL-2.0-or-later ist kompatibel).
2. **Haltepunkt 2 bestätigt, mit Düsenbindung:** Schneide `max(1,0 mm; 2 × Düse)`, Höhe 12 mm, Griffkante 6 mm breit und 2 mm hoch; alle Werte stehen im Rezept und sind änderbar.
3. Import-Karte ohne Dialog: Zielbreite als Zahlenfeld (Höhe folgt dem Seitenverhältnis); der Regler „Schwelle“ zeigt die Kontur live.
4. Skizzen aus SVG/DXF/Bild sind gewöhnliche Skizzen (Regeln, Maße, Bereiche funktionieren); die Quelle wird als Asset gespeichert, damit „Neu nachzeichnen“ möglich bleibt.
5. Fotos (Kinderzeichnung): vor der Schwelle Graustufen und Hintergrundausgleich (großes Weichzeichnen abziehen), damit Schatten nicht zur Kontur werden.

## Festlegungen Teil d (2026-12-23)
1. **Eingang** ist ein geschlossener Skizzen-Bereich, mit derselben Verweis-Technik wie „Ziehen“. Ändert sich die Skizze, folgt die Form;
   ist der Bereich nicht sicher zuzuordnen: „braucht Hilfe“.
2. **Die Zeichnung ist die Größe des Plätzchens:** Innenseite der Schneide = Umriss, die Wand liegt außen. Löcher im Bereich werden zu eigenen
   Schneiden, die schmale Stege auf Höhe des Griffrands halten (Wert „Löcher mit ausstechen“, Voreinstellung aus).
3. **Werte:** Schneide `max(1,0; 2 × Düse)` beim Anlegen, Höhe 12, Rand 6 breit und 2 hoch, alle änderbar, Griffe für Höhe und Randbreite. Der Rand
   liegt auf dem Bett, die Schneide zeigt nach oben. „Schneide schärfen“ verjüngt die letzten 2 mm auf 1 × Düse, Voreinstellung aus.
4. **Ergebnis präzise (B-Rep)**, geprüft mit BRepCheck. Scheitert der exakte Versatz, wird der Umriss auf 0,01 mm als Linien und Bögen angenähert und
   damit versetzt; nie ein stiller Fehler, nie ein Bruchstück. Die zehn Zeichnungen aus Teil c, Stern, Herz, Schneeflocke und eine Engstelle sind Pflicht-Testfälle.
5. **Zu feine Einschnitte** (schmaler als die doppelte Wand): Die Form entsteht, dazu ein Hinweis mit Ort und „Größer machen“ bzw. „Dünnere Schneide“, soweit das hilft.
6. **Einstiege:** in der Skizze mit gewähltem Bereich, Deko ▸ Generatoren, Befehlssuche und „Als Ausstechform“ in der Import-Karte für Bilder (ein Undo-Schritt).
7. **Kein neues Dateiformat**, nur ein neuer Schritt-Typ; Testdatei unter der aktuellen Nummer.
8. Die Mission „Ausstechform aus einer Zeichnung“ benutzt den Generator.
9. **Tempo:** unter 1 s für eine nachgezeichnete Kontur, sonst im Hintergrund mit Abbruch.

## Abschlussvermerk Teil a (2026-12-04)
- `io::importSvg` (`src/io/src/svg_import.cpp`, nanosvg, keine neue Abhängigkeit): gerade Béziers → Linie, Kreisstück → Bogen (vier Viertel, geschlossen → Kreis), sonst Spline durch Punkte auf der Kurve, getrennt an Knicken (> 5°). Genauigkeit 0,01 mm, bei großen Radien 0,1 % des Radius.
- Einheiten: nanosvg rechnet mit 96 px je Zoll; Zielbreite 0 = Größe der Datei. Mitte der Zeichnung auf dem Ursprung, y nach oben, Seitenverhältnis fest.
- Import als **ein** Undo-Schritt über `makeImportFile`: Skizzen-Schritt auf der Bodenebene, die SVG-Datei liegt als Asset (Wort `asset`).
- Import-Karte `SvgImportCard.qml` (Zielbreite als Zahlenfeld), Dateiauswahl und Ablegen nehmen `.svg`.
- Grenzen: höchstens 5000 Elemente (Rest wird gezählt und gemeldet); Füllungen, Farben, Text und Bilder in der SVG werden ignoriert; die Skizze liegt immer auf der Bodenebene.
- Offen: „Neu nachzeichnen“ aus dem Asset (kommt mit Teil c), SVG auf eine Fläche legen.

## Abschlussvermerk Teil b (2026-12-04)
- `io::importDxf` (`src/io/src/dxf_import.cpp`, eigener Leser, ASCII-DXF, keine neue Abhängigkeit): LINE, CIRCLE, ARC, LWPOLYLINE (Bulge → Bogen, geschlossen → letzte Seite) und SPLINE (Passpunkte, sonst B-Spline aus Stützpunkten und Knoten abgetastet). Andere Elemente (Text, Schraffur, Blöcke, 3D-Polylinien) werden gezählt und gemeldet.
- Einheit aus `$INSUNITS` (Zoll, Fuß, cm, m …), ohne Angabe Millimeter; Zielbreite wie bei SVG, mittig auf dem Ursprung, nie verzerrt.
- Dieselbe Import-Karte, derselbe Undo-Schritt, die Quelle liegt als Asset. Binär-DXF wird nicht gelesen (gilt als unlesbar).
- Offen: Gewichte (NURBS) und Blöcke/Einfügungen, ELLIPSE.

## Abschlussvermerk Teil c (2026-12-04)
- `io::traceImage` (`src/io/src/trace.cpp`, eigene Umsetzung, ohne Qt, keine neue Abhängigkeit): Hintergrundausgleich (Papier = lokales Helligkeitsmaximum, geglättet; nur auf Wunsch, die Karte schlägt ihn bei ungleichem Licht vor), Otsu oder Schwelle vom Regler, Flecken und Löcher unter 1,5 ‱ der Bildfläche (mindestens 8 px) entfernen, **Marching Squares auf den Grauwerten** (Teilpixel-genau, Sattel nach Mittelwert), Douglas-Peucker (0,7 px), Anpassung je Kontur: Kreis (alle Punkte auf einem Kreis, Abweichung ≤ 1,2 % des Radius), sonst an Ecken (Knick > 40°) geteilt in Linien und Splines, ohne Ecken ein geschlossener Spline.
- Bilder lädt `ImportController` mit `QImage` (PNG, JPG, BMP, GIF, TIFF; durchsichtig = weißer Grund), verkleinert auf höchstens 800 px für die Live-Kontur; die Bilddatei liegt als Asset im Projekt. Kein stb nötig.
- Karte `ImageImportCard.qml`: Vorschau der Kontur live, Regler „Schwelle“ (Start: Otsu), „Helle Linien auf dunklem Grund“, „Hintergrund ausgleichen“, Breite als Zahlenfeld; Import ist **ein** Undo-Schritt.
- **Qualität gegen bekannte Flächen** (Test `[quality]`, zehn Zeichnungen 400 × 400, Vorgabe ≤ 2 %): Kreis −0,34 %, Ellipse −0,51 %, Quadrat −0,83 %, schiefes Rechteck −0,55 %, Stern −0,06 %, Herz −0,41 %, Ring −0,39 %, Buchstabe L −1,65 %, zwei Punkte mit Balken −0,93 %, Halbmond −0,50 %; höchstens 80 Stützpunkte je Bild.
- **Vergleich mit potrace: nicht gemacht.** potrace ist auf dem Rechner nicht installiert und wurde nicht ohne Erlaubnis geholt. Offline nachzuholen: dieselben zehn Zeichnungen als PBM schreiben, `potrace -b svg -t 2 -a 1.0 --flat`, Fläche der Pfade und Zahl der Stützpunkte messen; Festlegung 1 verlangt Flächenabweichung ≤ 2 % und höchstens das 1,5-fache an Stützpunkten. Bis dahin gilt die eigene Umsetzung (Empfehlung der Anleitung).
- Grenzen: Der Hintergrundausgleich löscht einen sehr großen schwarzen Fleck (breiter als ein Zwanzigstel des Bildes), wenn er an ein Schattenmuster grenzt; dann ausschalten. Keine Farbbilder in Ebenen zerlegen (Nicht tun). „Neu nachzeichnen“ aus dem Asset und die Einstellung „Flecken“ als Regler sind offen.

## Abschlussvermerk Teil d (2026-12-23)
- Schritt `cookieCutter` (`src/features/src/cookie_cutter.cpp`). Der Umriss wird in `cutter_outline.*` zu Linien und Bögen (gerade Stücke, Bögen und Kreise exakt,
  Kurven auf 0,01 mm). Ein feines Vieleck, von Manifold versetzt, sagt, welche Stücke übrig bleiben; aus ihnen entsteht der exakte Versatz. Den Körper baut
  `src/geometry/occt/src/cutter_body.*` direkt aus Prismen und ebenen Flächen, ohne Boolesche Verknüpfung (nur die Stege werden vereint). Rauminhalt gegen die ebene Fläche geprüft.
- Schritte dürfen ihre Griffe jetzt mit dem Ergebnis liefern (`FeatureResult::handles`), weil die Lage erst aus dem Umriss folgt.
- Bild mit mehreren getrennten Formen: je Form eine Ausstechform (die zwölf größten, der Rest wird gemeldet).
- „Größer machen“ vergrößert die Zeichnung samt Maßen (bis 4-fach), nicht wenn sie Kanten eines Körpers folgt.
- Ohne gewählten Bereich öffnet der Einstieg die Skizze und wartet auf den Klick in den Bereich.
- Weiter geltend: Gestochen wird mit der Schneide nach unten, das Plätzchen ist also das Spiegelbild der Zeichnung. Bei Schrift vorher spiegeln.
- Einschnitte, in denen die Wand dünner als eine gedruckte Linie würde (1,2 × Düse), werden am Ende abgerundet. Der Hinweis „Zu schmal“ kommt nicht bei Einschnitten,
  die spitz zulaufen, auch wenn ihr Ende einige Zehntel mm breit ist (so enden abgezeichnete Kerben).
- Offen: Präge-Einsatz und Stempel (Baukasten, AP-5.13).

## Haltepunkte
1. **potrace** (GPL-2.0-or-later, kompatibel) einbinden **oder** eigene Umsetzung (Schwelle, Marching Squares, Kurvenglättung)? Phasendatei verlangt
   Entscheidung nach Qualitätsvergleich: beides an 10 Testbildern vergleichen (Bilder + Ergebnisse in den PR), dann ADR. Empfehlung vorab: eigene
   Umsetzung, wenn sie bei den Testbildern gleichwertig ist (keine neue Abhängigkeit).
2. **Ausstechform-Maße:** Schneide 0,8–1,2 mm (mind. 2 × Düse), Höhe 12 mm, Griffkante 6 mm breit, 2 mm hoch. Bestätigen.

## Schritte
1. SVG → Skizze: nanosvg liefert kubische Béziers; in Skizzen-Splines bzw. Linien/Bögen wandeln; Einheiten (viewBox, mm/px) beachten. DXF: einfacher
   Leser für LINE, ARC, CIRCLE, LWPOLYLINE, SPLINE (eigener Leser, kein neues Paket). Dialog-frei: Import-Karte mit Zielbreite (Zahlenfeld), Seitenverhältnis fest.
2. Bild nachzeichnen: Bild laden (stb_image), Graustufen, Schwelle (automatisch Otsu + Regler), Flecken unter Mindestgröße entfernen, Kontur (Marching
   Squares), Glättung + Kurven-Anpassung (Douglas-Peucker + Bézier-Fit), Ergebnis Skizze. Vorschau live beim Regler.
3. Ausstechform-Generator (Feature-Typ `cookieCutter`, Eingang Skizzen-Bereich): Außenkontur nach innen/außen versetzen (Schneide), zweite Versetzung
   (Griffkante), zwei Extrusionen + Vereinen. Spitze Innenecken: Versatz rundet sie ab (Hinweis bei Details < Wandstärke).
4. Regel 10, Meldungen (offene Pfade, zu feine Details), Baukästen-tauglich (AP-5.13).

## Tests
SVG-Kreis 50 mm → Skizzen-Kreis r 25; DXF-Rechteck; Testbild (schwarzer Kreis auf weiß) → Kontur mit Fläche ±1 %; Ausstechform aus Stern → gültig,
Wand = Vorgabe (Messung).

## Abnahme
So probierst du es aus: Foto einer Zeichnung importieren, Schwelle schieben, Breite 80 mm, „Ausstechform“ → druckbare Form. Stoppuhr < 2 min.

## Nicht tun
Keine Farbbilder in mehrere Ebenen zerlegen (das ist Motiv-Bibliothek/Relief).
