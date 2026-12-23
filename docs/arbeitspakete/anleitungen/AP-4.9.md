# AP-4.9 Kaleidoskop-Modus

**Größe:** M · **Phasendatei:** AP-4.9

## Ziel
Radiale Symmetrie (n-fach, optional gespiegelt) als **Live-Modus**: Man zeichnet oder modelliert in einem Segment, alle anderen aktualisieren sich in
Echtzeit. Geht in Skizzen (Schneeflocken, Mandalas) und mit Körpern. Eine eigene Schneeflocke gelingt in unter 3 Minuten von Hand.

## Voraussetzungen
AP-2.8 (Kreismuster, Spiegeln), AP-2.1 (Skizzen).

## Vorher lesen
AP-2.8-Anleitung (`circularPattern`, `mirror`); AP-2.1/2.2 (Skizzen-Datenmodell).

## Zerlegung (2026-12-03)
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | Datenmodell: Eigenschaft der Skizze (`kaleidoN`, `kaleidoMirror`, Mittelpunkt), Dateiformat-Version mit Migration, abgeleitete Kopien (rein) | M |
| **b** | Skizzen-Modus: Segment-Grenzen, Zeichnen im Segment, Kopien live, Undo nimmt alle mit | M |
| **c** | Bereichserkennung über Segmentgrenzen (AP-2.1g), Verschmelzen berührender Kurven | S |
| **d** | Körper: Schritt `kaleidoscope` über `circularPattern` (+ `mirror`) | S |
| **e** | Leistung messen (< 50 ms bei n = 12 und 200 Kurven), Regel 10, Fenster-Test | S |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 bestätigt:** Kaleidoskop ist Eigenschaft der Skizze; die Kopien sind abgeleitet, nicht editierbar, zählen aber für Bereiche und Körper. Bei Körpern ein Schritt `kaleidoscope`.
2. n von 2 bis 32 (Standard 6), „gespiegelt“ verdoppelt die Zahl der Segmente; Mittelpunkt Standard = Ursprung der Skizze, per Punkt verschiebbar.
3. Zeichnen außerhalb des Segments: der Punkt wird in das Segment zurückgedreht (nicht abgelehnt), ein Hinweis erscheint einmal je Sitzung.
4. Dateiformat: neue Format-Version (Skizzen-Felder optional, alte Dateien unverändert lesbar), Roundtrip- und Migrationstest.

## Abschlussvermerk Teil a (2026-12-04)
- Datenmodell: `SketchData::kaleidoscope` (optional) = `SketchKaleidoscope {n, mirror, centre}`; n 2 bis 32, Mittelpunkt endlich (`kaleidoscopeUsable`, Teil von `consistent()` und `fingerprint()`).
- Dateiformat **7**: Skizzen-Feld `kaleidoscope` {n, mirror, centre}, nur geschrieben, wenn der Modus an ist; Migration 6 → 7 ohne Umschreiben (fehlendes Feld = aus). Tests: Roundtrip (exakte Zahlen), Datei im Format 6 öffnet, beschädigtes Feld (n, Mittelpunkt, fehlendes Wort) abgelehnt, unbekanntes Feld wird gemeldet. Falls ein anderes Paket Format 7 zuerst belegt, wird dieses 8 (nur `currentFormatVersion`, Migrationstabelle und Tests).
- Abgeleitete Kopien als reine Funktion (`core/kaleidoscope.h`): `kaleidoscopeCopies` (Drehungen um 360°/n; mit „gespiegelt“ zusätzlich je Drehung die Spiegelung an der u-Linie durch den Mittelpunkt; Kopie-Ids `L1@1` …, Bogen bleiben gegen den Uhrzeigersinn), `kaleidoscopeElements` (Original + Kopien für die Bereichserkennung), `kaleidoscopeFold` (Punkt außerhalb des Segments zurückdrehen, Festlegung 3). Nichts wird gespeichert.
- Festlegung: das Segment ist 360°/n (gespiegelt 180°/n) breit und beginnt an der u-Achse der Skizze.
- Offen: Teile b bis e (Skizzen-Modus, Bereiche, Körperschritt, Leistung/Fenster-Test).

## Abschlussvermerk Teil b (2026-12-04)
- Skizzen-Modus: Schalter „Kaleidoskop“ im Werkzeugkasten der Skizze (Taste Q, Pfeil: 3/4/5/6/8/12 Segmente und „Gespiegelt“; Standard 6). Ein- und Ausschalten und jede Änderung ist ein Undo-Schritt (`setSketchKaleidoscope`, Rezeptsatz vorhanden).
- Segment-Grenzen gestrichelt, die abgeleiteten Kopien blass, live aus `kaleidoscopeCopies` bei jedem Neuzeichnen. Kopien sind nicht greifbar und nie gespeichert, darum nimmt Undo einer Zeichnung alle mit.
- Zeichnen außerhalb des ersten Segments: jeder Punkt eines neuen Elements wird mit `kaleidoscopeFold` zurückgedreht, Hinweis `kaleidoFolded` einmal je Sitzung. Elemente, die einer Körperkante folgen, bleiben unberührt.
- Regel 10: Name, Tooltip-Karte, Hinweiszeile, Synonyme (kaleidoskop, mandala, symmetrie, schneeflocke, radial) in `SketchToolCatalog.qml`; Texte deutsch und englisch.
- Festlegung: n lässt sich in Teil b nur über die Voreinstellungen wählen, `setKaleidoscope(n, mirror)` nimmt 2 bis 32 (Zahlenfeld folgt mit Teil e). Der Mittelpunkt bleibt der Ursprung (Verschieben offen).
- Offen: Bereiche über Segmentgrenzen (c), Körperschritt (d), Leistung, Fenster-Test, freie Zahl für n, Mittelpunkt verschieben (e).

## Abschlussvermerk Teile c, d, e (2026-12-22)
- **c Bereiche:** Bereichserkennung in Skizze und in Extrudieren, Drehen, Übergang und Profil des Entlangziehens rechnet mit Original und Kopien (`computeSketchRegions(kernel, SketchData)`). Kurven, die an der Segmentgrenze enden, verbinden sich mit ihren Kopien; der Zeiger rastet beim Zeichnen auf den Grenzen ein (`SketchSnapKind::border`).
- Kopien heißen jetzt `L1@k` (gedreht) und `L1@km` (gespiegelt), damit eine Kennung das Umschalten von „Gespiegelt“ übersteht. Ein Bereich um den Mittelpunkt, an dem alle Kopien einer Kurve beteiligt sind, trägt `L1@*` und bleibt auch bei anderem n derselbe. Fällt eine einzeln benutzte Kopie weg, meldet der Schritt „braucht Hilfe“ (Regel 6). Deckungsgleiche Kopien zählen einmal.
- **d Körper:** Schritt `kaleidoscope` (Zahl 2 bis 32, `mirrored`, Achse), Menü und Befehlssuche bei den Mustern, Griff für die Zahl in ganzen Schritten. Festlegung: Er wirkt auf die gewählten Körper, nicht von selbst auf später gebaute; je gewähltem Körper ein Ergebnis, Beginn mit 6 Segmenten ungespiegelt um die senkrechte Achse.
- **e Skizze:** freie Zahl für n und Mittelpunkt als Zahlenfelder im Aufklappmenü des Werkzeugs; der Mittelpunkt lässt sich ohne aktives Werkzeug ziehen (ein Undo-Schritt, Esc bricht ab).
- Dateiformat unverändert; ein älteres Programm meldet den Schritt als unbekannt und behält ihn.
- Leistung: 200 Kurven bei n = 12 werden in rund 2 ms neu gezeichnet (Test: < 50 ms). Die Bereiche dazu (2400 Kurven) brauchen rund 0,7 s und laufen im Hintergrund.
- Lose Linienenden im Inneren eines Bereichs werden beim Ziehen und Drehen weggelassen; vorher entstand daraus ein ungültiger Körper (auch ohne Kaleidoskop).
- Das Menü der Zeichenarten öffnet neben der Werkzeugliste, wenn es darunter nicht ins Fenster passt; die Wahl einer Zeichenart wirkte vorher nicht (behoben).
- Offen: Handversuch „Schneeflocke in unter 3 Minuten“; bei 800 px Fensterhöhe ragt die Werkzeugliste der Skizze unten knapp aus der Ansicht.
- Festlegung: Pfade beim Entlangziehen und Achslinien beim Drehen nehmen nur gezeichnete Linien, keine Kopien.

## Haltepunkte
1. **Umsetzung in Skizzen:** Empfehlung: Kaleidoskop ist eine **Eigenschaft der Skizze** (Werte `kaleidoN`, Wort `kaleidoMirror`, Mittelpunkt);
   gezeichnet wird im Segment, die Kopien sind abgeleitete Kurven (nicht editierbar, aber Teil der Bereichserkennung). Bei Körpern: ein Schritt
   `kaleidoscope` = `circularPattern` (+ `mirror`) über alle Körper, die nach dem Einschalten im Segment entstehen. Bestätigen.

## Schritte
1. Skizze: Segment-Grenzen gestrichelt anzeigen, Zeichnen nur im Segment (Hinweis, wenn außerhalb), Kopien live (Renderer zeichnet die abgeleiteten
   Kurven blass), Bereichserkennung (AP-2.1g) mit allen Kopien; Verbindung über Segmentgrenzen: Kurven, die die Grenze berühren, verschmelzen.
2. Körper: Modus einschalten (Werkzeug Muster ▸ Kaleidoskop), n und Spiegeln wählen; neue Körper im Segment bekommen automatisch das Muster.
3. Leistung: Live-Aktualisierung < 50 ms bei n = 12 und 200 Kurven (messen).
4. Regel 10 („kaleidoskop“, „mandala“, „symmetrie“, „schneeflocke“, „radial“).

## Tests
Linie im Segment, n = 6 → 6 Kopien mit richtigen Winkeln; gespiegelt → 12; Bereiche über Segmentgrenzen korrekt; Undo einer Zeichenaktion nimmt alle
Kopien mit (sie sind abgeleitet).

## Abnahme
So probierst du es aus: Skizze, Kaleidoskop 6 gespiegelt, ein paar Linien im Segment → Schneeflocke; Ziehen → Körper. Stoppuhr < 3 min.

## Nicht tun
Kein Kaleidoskop für Verformen/Verschmelzen in diesem AP.
