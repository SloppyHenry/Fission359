# AP-5.8 Baukasten-Engine

**Größe:** L, Teile a–d · **Phasendatei:** AP-5.8

## Ziel
Die Maschine hinter allen Baukästen: Ein Baukasten ist eine **Datendatei** (Schritte → Optionsgruppen → Optionen → Abbildung auf Features, Werte,
Bausteine, Motive), validiert gegen ein Schema. Die Baukasten-Leiste ersetzt links die Seitenleiste: Schrittleiste (frei anspringbar), Optionskacheln
mit **Live-Vorschau am eigenen Modell**, „▸ Mehr“, Weiter/Zurück, „Frei weiter“. Das Ergebnis ist eine **Rezept-Gruppe** normaler Schritte; Doppelklick
öffnet den Baukasten wieder. Frei geänderte Schritte sind „von dir angepasst“ und werden nur auf Nachfrage überschrieben. „Überrasch mich“ mit Schloss
je Schritt, reproduzierbar per Seed. „Meine Kombinationen“ speichern/laden. Optionen, die nicht zum Drucker passen, werden erklärt statt versteckt.

## Voraussetzungen
AP-2.9, AP-5.3 (Gruppen im Rezept, Bausteine), AP-1.9 (Rezept).

## Vorher lesen
`docs/07-baukaesten.md` (**ganz**, Grundregeln 1–9 verbindlich), `docs/02-ux-konzept.md` §3, §11; `docs/08-gestaltung.md`.

## Festlegungen (2026-12-23)
1. **Option → Rezept:** Jede Option ist eine Liste von Operationen einer kleinen, festen Sprache: `setValue`, `setText`, `addStep`, `removeStep`, `placePart`,
   `setColour`. `placeMotif` ist als Name vorgesehen und kommt mit AP-5.9; bis dahin lehnt der Lader es ab. Schritte der Gruppe haben **Rollen**
   (z. B. `background`, `frame`), über die Optionen sie finden. Keine Skriptsprache. Als ADR festhalten („Baukästen als Daten“).
2. **Texte stehen in der Baukasten-Datei**, deutsch und englisch, wie bei den Bausteinen (`core::LocalText`). Der Lader verlangt beide Sprachen. So kommt ein
   neuer Baukasten ohne Code-Änderung aus. Kein `KitTexts.js`.
3. **„Von dir angepasst“:** Die Gruppe merkt sich je Rolle einen Fingerabdruck der Werte, die der Baukasten zuletzt gesetzt hat. Weicht der jetzige ab, gilt die
   Rolle als angepasst (Zeichen an Schritt und Option). Eine Option, die sie ändern würde, fragt in der Leiste (kein Dialog): „Übernehmen“ oder „Meins behalten“.
4. **Zustand in der Gruppe** (Baukasten, gewählte Optionen, Seed, Rollen, Fingerabdrücke): Dateiformat **13** mit Migration, Roundtrip und Testdatei. Fehlt der
   Baukasten beim Öffnen, bleibt die Gruppe eine gewöhnliche Gruppe.
5. **Leiste** nach der Skizze in `docs/07-baukaesten.md`, mit den Bausteinen aus `docs/08-gestaltung.md`; kein eigenes Mockup. Einstieg: Formen ▸ Baukästen und
   Befehlssuche; der Startbildschirm kommt mit AP-5.4.
6. **Erster echter Baukasten: „Namens- und Türschild“** (Form → Rand → Text → Befestigung → Farben), nur aus vorhandenen Formen, Text und Bausteinen. Er dient
   zugleich als Abnahme. Dazu ein kleiner Test-Baukasten nur in den Tests. Der Generator „Namensschild“ (AP-4.8f) entfällt damit.

## Stand (2026-12-23): alle Teile fertig
- **Einen Baukasten schreiben:** `resources/kits/<key>.json` nach `schema.json`; Vorbilder `nameSign.json` und `tests/fixtures/kits/tag.json`. `start`
  legt alle Schritte in Bau-Reihenfolge an, die Optionen entfernen, ersetzen oder ändern sie. Letzter Schritt ist immer `place` (Lage des fertigen Objekts).
  Die Tests prüfen jede Datei und jede Option; ADR-0018 erklärt die Regeln.
- **Orte:** Plan und Prüfung `core/kit.h`, Anwenden `kit_apply.cpp`, Lader `io/kit_file.h`, Leiste `KitController` und `KitPanel.qml`.
- **Fingerabdruck:** Die Gruppe merkt sich die Werte selbst (`KitRole::made`), keinen Hash. So bleibt eine Änderung an einem Wert erhalten, wenn eine
  Option einen anderen Wert desselben Schritts setzt.
- **Vorschau (Teil c):** `KitPreviews` rechnet mit einem Faden auf einer Kopie, sichtbarer Schritt und gewählte Option zuerst. Er ruht, solange das Modell
  rechnet, und 200 ms nach jeder Taste, jedem Ziehen und jedem Mausrad. Höchstens 200 Bilder. Das Bild zeigt, was „Übernehmen“ ergäbe, ohne Schritte
  nach der Gruppe. Die gewählte Option wird aus dem fertigen Ergebnis des Programms gezeichnet,
  wenn nach der Gruppe kein Schritt folgt. Messwerte für das Schild auf einem stark belegten Rechner: erste Kachel 0,1 s nach dem fertigen Modell, ab dem
  Öffnen 1,4–1,8 s (das Modell selbst rechnet so lange), alle 23 in 15–21 s, Oberfläche höchstens 9 ms belegt. Nachmessen: Test „pictures of the
  sign, how long they take“ und Aktion `kitpictures`. **Offen:** Das Verbinden der Buchstaben mit der Platte dauert je Option rund 1 s;
  gleiche Schriftzüge zwischen den Kacheln wiederverwenden.
- **Würfel (Teil d):** `core/kit_dice.h`, eigener Zufallsgenerator, je Entscheidung eine eigene Folge: Ein Schloss ändert die übrigen Würfe nicht. Schlösser
  gelten nur, solange der Baukasten offen ist. Der Würfel-Code hat sechs Zeichen.
  `"dice": false` nimmt eine Option vom Würfeln aus (Schild: „Ohne Text“).
- **Kombinationen (Teil d):** `services/kit_combinations.h`, eine Datei je Kombination im Ordner `combinations` der Programmdaten, ohne die Wörter.
- **Drucker (Teil d):** `requires` je Option: `bedX`, `bedY` (auch gedreht), `bedZ`, `colours` (mindestens), `nozzle` (größte Düse, mit der es noch geht)
  und ein `tip` in beiden Sprachen. Die Leiste warnt zusätzlich, wenn das fertige Modell nicht aufs Bett passt.

## Teil 5.8a – Format und Validierung
Schema `resources/kits/schema.json`, Baukästen `resources/kits/<id>.json` (Texte siehe Festlegung 2).
Lader mit Validierung (Pflichtfelder, bekannte Operationen, bekannte Feature-Typen/Bausteine/Motive) – Fehler im Protokoll und Baukasten ausgeblendet.
Test: jede mitgelieferte Datei gültig; ein Test-Baukasten ohne Code-Änderung lädt und läuft (Akzeptanzkriterium 1).

## Teil 5.8b – Engine und Rezept-Gruppe
Anwenden einer Option = **eine** Transaktion mit den Operationen (ein Undo-Schritt „Hintergrund: Stern“). Gruppe im Rezept (aus AP-5.3) mit Name des
Baukastens; Doppelklick öffnet den Baukasten mit dem Zustand der Gruppe (gewählte Optionen je Schritt werden in der Gruppe gespeichert – Dateiformat:
Roundtrip + Migration). Verlassen („Frei weiter“), frei ändern, wieder öffnen → eigene Änderungen bleiben (Akzeptanzkriterium 2).

## Teil 5.8c – Vorschau-Kacheln
Je Option im sichtbaren Schritt: Kopie des Dokuments, Option anwenden, neu berechnen, offscreen rendern (kleines Bild), zwischenspeichern
(Schlüssel = Dokument-Revision + Option). Im Hintergrund, abbrechbar, sichtbarer Schritt zuerst, Platzhalter bis fertig. Erste Kachel < 1 s, UI nie blockiert
(Akzeptanzkriterium 3, messen). Speicher begrenzen (z. B. 200 Bilder).

## Teil 5.8d – Würfeln, Kombinationen, Drucker
„Überrasch mich“: je Schritt zufällige Option (Seed sichtbar/kopierbar), Schloss nimmt Schritte aus. „Meine Kombinationen“: gewählte Optionen + Seed als
kleine Datei im Benutzerordner. Drucker-Bewusstsein: Optionen haben Bedingungen (`requires: bedX >= 150`, `colours >= 2`); nicht erfüllt → Kachel
ausgegraut mit Satz („Passt nicht auf dein Bett (180 mm). Tipp: Klappkarte“).

## Abnahme
Kriterien 1–3. So probierst du es aus: Test-Baukasten öffnen, Optionen durchklicken (Kacheln zeigen das eigene Modell), Frei weiter, etwas ändern,
Gruppe doppelklicken → „von dir angepasst“ markiert.

## Nicht tun
Keine Baukasten-Logik in Code für einzelne Baukästen (Grundregel 9). Keine Online-Baukästen.
