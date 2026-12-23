# AP-3.7 Große Modelle teilen

**Größe:** M · **Phasendatei:** AP-3.7

## Ziel
Ein Körper, der nicht aufs Bett passt, lässt sich an Ebene(n) teilen; das Programm schlägt das bei „passt nicht aufs Bett“ selbst vor. Verbinder
werden automatisch ergänzt: **Zapfen** (mit Spiel), **Schwalbenschwanz**, **Stiftlöcher** für Filament-Stücke oder Magnete. Alles bleibt im Rezept
änderbar. Ein 400 mm langes Teil wird für ein 256-mm-Bett in 2 Teile mit Zapfen geteilt.

## Voraussetzungen
AP-1.7e (Teilen), AP-3.3 (Spiel), AP-3.2 (Bett-Prüfung).

## Vorher lesen
AP-1.7-Anleitung Teil e (`split`, Ausweich-Schritt „Verschoben“), AP-3.3 (Spiel im aufnehmenden Teil), AP-3.2.

## Haltepunkte
1. **Anordnung nach dem Teilen:** Empfehlung: Die Teile bleiben im Modell an ihrem Platz (zusammengesetzt sichtbar); für den Druck legt der Export
   sie automatisch nebeneinander auf je ein Bett/eine Platte (3MF mit mehreren Platten, soweit die Slicer das lesen). Alternative: Teile im Modell
   auseinanderlegen (dann sieht man das Ganze nicht mehr).
2. **Magnet-Größen:** gängige Scheibenmagnete 6×2, 8×3, 10×3 mm als Auswahl; bestätigen.

## Festlegungen (2026-12-03, Umsetzung)
1. Anordnung: Teile bleiben im Modell zusammengesetzt (Empfehlung). Der Export auf mehrere Platten bleibt offen (AP-3.8).
2. Kein neuer Feature-Typ: `split` bekommt das Wort `connector` (none | pegs | pinHoles, Standard none, alte Dateien unverändert) und die Zahlen `pegDiameter` (6), `pegLength` (8), `pegCount` (1 bis 4, Standard 2), `clearance` (Spiel je Seite). Die Zahlen sind nur sichtbar, wenn ein Verbinder gewählt ist.
3. Zapfen wachsen aus Teil A (unterhalb der Ebene) 8 mm in Teil B, B bekommt Löcher Ø + 2·Spiel, 0,2 mm tiefer (gleiche Passung wie AP-3.3). Stiftlöcher: beide Teile bekommen ein Loch, je halb so tief wie die Stiftlänge. Magnete: Stiftlöcher mit Durchmesser und Länge des Magneten (6×2, 8×3, 10×3); Knöpfe dafür offen.
4. Lage: die Zapfen sitzen in einer Reihe entlang der längeren Seite des Körperkastens, mittig in der anderen (einfacher Querschnitt; kein Erkennen freier Kreise). Passen sie nicht (Durchmesser + Spiel ≥ halbe dünne Seite) → Fehler „Zapfen passen nicht in den Schnitt“.
5. „Für den Druck teilen“ (Menü Körper, Befehlssuche): teilt in der Mitte quer zur längsten Seite, Zapfen mit Spiel aus dem Druckerprofil, Durchmesser ein Drittel der dünnen Seite (höchstens 6 mm). `exceedsBed` meldet, ob der Körper größer als das Bett ist; siehe Festlegung 11.
6. Offen: 3MF mit echten Platten der Slicer.

## Schritte
1. Vorschlag: Druckcheck-Fund „passt nicht aufs Bett“ bietet „Teilen“ an: kleinste Anzahl Schnitte senkrecht zur längsten Achse, Lage so, dass
   jedes Teil passt und der Schnitt eine einfache Querschnittsfläche hat (Suche wie `plainCut` aus AP-2.4).
2. Feature-Typ `splitForPrint` oder Ausbau von `split`: mehrere Ebenen, je Ebene Verbinder-Art (none | pegs | dovetail | pinHoles | magnets) mit
   Werten (Anzahl, Größe, Spiel aus Profil). Verbinder werden im Querschnitt platziert (größte freie Kreise im Querschnitt: Punkte mit maximalem
   Abstand zum Rand, einfacher Raster-Ansatz), Zapfen an Teil A angesetzt, Loch (+Spiel) in Teil B.
3. Griffe: Schnittebene verschieben (Pfeil), Verbinder anklicken zum Auslassen.
4. Export nach Haltepunkt 1.

## Tests
Quader 400×40×20, Bett 256 → 2 Teile, jedes ≤ 256, 2 Zapfen Ø 6 mit 0,2 Spiel (Golden: Volumen Teil A + Teil B = Original + Zapfen − Löcher);
Schnittebene verschieben → Teile folgen; Undo.

## Abnahme
So probierst du es aus: Quader 400 mm lang → Druckcheck rot „passt nicht aufs Bett“ [Teilen] → zwei Teile mit Zapfen, Export 3MF mit zwei Platten.

## Nicht tun
Keine Teilung entlang freier Kurven. Keine Puzzle-Verbinder.
7. Magnet-Voreinstellungen (6×2, 8×3, 10×3 mm): Knöpfe neben „Stiftlöcher“ setzen Durchmesser und Gesamttiefe (zwei Magnete, je einer pro Teil). 
8. Schwalbenschwanz: Verbinder `dovetail`, ein Zapfen mit Trapezschnitt (fern 100 % des Durchmessers breit, nah 60 %, so tief wie breit) in einem um das Spiel größeren Loch; geschlossene Tasche, kein offener Schlitz. Mit eigenem Golden-Test.
9. Platten-Export: Schalter „Auf dem Druckbett anordnen“ in der Exportkarte (3MF, STL, OBJ). `io::arrangeOnPlates` legt jeden Körper flach aufs Bett und reiht sie zeilenweise auf Platten in Bettgröße des Druckerprofils; was nicht passt, kommt auf die nächste Platte rechts daneben (alle Platten in einer Datei, ein zu großer Körper allein). Echte Mehrplatten-3MF (Slicer-eigene Plattenverwaltung) bleibt AP-3.8.

10. **Verbinder einzeln weglassen** (2026-12-23): Text `without` am `split`-Schritt, Nummern ab 1 („1, 3“), Standard leer; Nummern ohne Verbinder ändern nichts. Umschalten über die Nummer auf
   dem Schnitt in der Ansicht oder im Feld rechts, je ein Undo-Schritt. Das Dateiformat bleibt gleich (wie ADR-0015: neuer Wert mit Voreinstellung); älteren Schritten ohne den Text fügt `makeSetFeatureTextOr` ihn beim ersten Ändern hinzu.
11. **So viele Schnitte wie nötig** (2026-12-23): `planPrintCuts` plant, bis jedes Teil samt Zapfen aufs Bett passt, auch über mehrere Achsen; ein Schnitt läuft nie durch einen Zapfen eines früheren.
   Ergebnis sind mehrere `split`-Schritte und je Teil ein `place`-Schritt, zusammen ein Undo-Schritt. Höchstens 40 Schnitte, sonst sagt das Programm, dass es nicht geht. Passt der Körper schon, wird wie bisher in der Mitte geteilt.
12. Ein Teil mit Verbindern ließ sich nicht ein zweites Mal mit Verbindern teilen (doppelte Flächennamen). Behoben: Nur in diesem Fall tragen die neuen Flächen den Schritt im Namen, gespeicherte Namen bleiben.
13. Zapfen bei „Für den Druck teilen“: zwischen zwei Löchern bleiben mindestens 2 mm; auf kleinen Schnitten werden die Zapfen dünner, unter 3 mm ist es nur einer. Mehrfach geteilte Körper zählen ihre Teile durch („Teil 1“ bis „Teil n“).
14. **Verbinder nur im Material:** Jeder Verbinder braucht sein Loch samt mindestens 1,2 mm Wand ganz im Körper, auf beiden Seiten des Schnitts über die ganze Tiefe (`connectorPlaces`). Zuerst zählt der gewohnte Platz (`connectorSpots`, in einer Reihe am Körperkasten); in einem Quader ist er immer frei, solche Dateien ändern sich nicht. Sonst kommt der nächste freie Platz im Querschnitt, möglichst so weit von den anderen wie in der Reihe; die Nummern bleiben, auch weggelassene Verbinder behalten ihren Platz. Findet sich keiner, entfällt der Verbinder, und das Panel sagt es mit Lösung (Hinweis `connectorsLeftOut`). Gesucht wird auf einem Raster (mindestens 0,5 mm), geprüft wird exakt.
