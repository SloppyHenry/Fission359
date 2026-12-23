# AP-5.1 Missions-Engine und erste Missionen

**Größe:** L · **Phasendatei:** `phase-5-lernen-bausteine.md`, AP-5.1

## Ziel
Neulinge lernen im Programm: geführte Mini-Projekte (3–10 min) mit Hervorhebung, die **den echten Modellzustand prüfen** („Super, der Quader ist 50 mm
breit!“) statt Weiter-Klicks zu zählen. Wer abweicht, bekommt einen sanften Hinweis, wird nie blockiert. Fortschritt wird gespeichert; Abbrechen und
Fortsetzen jederzeit. Missionen sind Datendateien: eine neue Mission braucht keinen Code. Ein Test spielt jede Mission per Skript durch.

## Voraussetzungen
AP-1.12 (Hinweise, Befehlskatalog). Für die Missionen 2–5 die jeweiligen Werkzeuge (Stern-Generator AP-4.8, Bohrung AP-2.7, Passung AP-3.3, Ausstechform AP-4.5).

## Vorher lesen
`docs/02-ux-konzept.md` §11 (Missionen, **Lotse**: ein-/ausschaltbar, blendet nur Hilfe, nie Werkzeuge), §15; `docs/08-gestaltung.md` (Lotse-Karte);
Mockup (Lotse „Schritt 1/8“); `docs/06-rueckfragen.md` R17 (kein Geführt/Experte-Modus).

## Haltepunkte
1. **Bedingungssprache:** Empfehlung: kleine, eigene, sichere Ausdruckssprache auf einem **Lese-Modell** des Dokuments (z. B. `bodies.count == 1`,
   `step(last).type == "box"`, `abs(step(last).width - 50) < 0.5`), ausgewertet mit dem vorhandenen Formelparser erweitert um Namen/Vergleiche –
   **kein** JavaScript-`eval` und kein Python. Bestätigen.
2. **Missionsformat:** JSON in `resources/missions/<id>.json`, Texte als Übersetzungsschlüssel? Problem: `qsTr` liest keine JSON-Dateien. Empfehlung:
   Texte in einer QML/JS-Datei `MissionTexts.js` mit `qsTr` (Schlüssel = Missions-Id + Schritt), JSON nur für Ablauf und Bedingungen.

## Festlegungen (2026-12-22)
1. **Bedingungen:** eigene kleine Ausdruckssprache (`core::Condition`) auf dem Zahlen-Parser der Formeln, ausgewertet auf einem reinen
   Lese-Modell (`ui::MissionContext`). Zahlen in mm, unabhängig von der Anzeige-Einheit. Fehlt das Gefragte noch (kein Quader da), ist der
   Vergleich falsch; eine unbekannte Frage ist ein Defekt: Eintrag im Protokoll, die Mission endet höflich.
2. **Texte stehen in der Missionsdatei**, immer `de` und `en`. Das ersetzt die Empfehlung aus Haltepunkt 2: Nur so kommt eine Mission ohne
   Code-Änderung hinzu. `scripts/tools/check_missions.py` (Job „Checks“ und Test `missions_complete`) prüft Sprachen, Bedingungen und Hervorhebungen.
3. **Ablauf:** Ein Schritt gilt, sobald sein Zustand erfüllt ist, auch beim Vorausarbeiten. Nach Rückgängig geht die Mission nicht zurück, der
   Lotse weist nur darauf hin (`stays`). Eine Mission startet in einem neuen Projekt-Tab.
4. **Lotse:** nicht modale Karte unten in der Ansicht; liegen dort Griffe, wandert sie nach oben, neben offene Galerien oder wird zur Pille.
5. **Fortschritt** in den Einstellungen je Mission (`missionProgress`), Lotse ein/aus unter `missionGuide`. Abzeichen ist ein Haken „Geschafft“.

## Abweichungen der Missionen von UX §11
- **Schlüsselanhänger:** Das Loch sind zwei Schritte (Zylinder setzen, zum Loch machen). Am Ende gilt neben „Im Slicer öffnen“ auch das
  Exportieren als Datei, denn nicht jeder hat einen Slicer auf demselben Rechner.
- **Stern:** Die Aufhänger-Öse kommt erst mit AP-5.3. Bis dahin ein Loch für den Faden. Statt einer Gravur auf der Kugel zeigt der letzte
  Schritt die Änderung im Rezept (8 → 6 Zacken).
- **Wandhalterung:** Zwei gesetzte Bohrungen statt Reihen-Muster. Das L liegt schon richtig herum für den Druck, „breiter“ ist eine Änderung
  der Ziehen-Höhe im Rezept.
- **Box:** Spiel 0,3 mm und gravierter Deckel mit 8 mm Schrift (die vorgegebenen 10 mm passen nicht jedem Wort). Der Druckcheck
  kommt vor dem Gravieren, denn schmale Stege zwischen Buchstaben meldet er rot.
- **Ausstechform:** Den Generator gibt es noch nicht (AP-4.5d). Aushöhlen scheitert an
  vielen durchgezeichneten Konturen. Deshalb wird der dicke Filzstift-Strich selbst zur Wand (15 hoch gezogen), ein Quader wird der Griff.

## So schreibst du eine Mission
Eine Datei `apps/fission359/resources/missions/<id>.json` anlegen (am besten eine vorhandene kopieren) und `check_missions.py` laufen lassen.
Zum Ausprobieren ohne Bauen: Ordner in `FISSION_MISSIONS_DIR` nennen. Jeder Text hat `de` und `en`.

| Feld | Bedeutung |
|---|---|
| `id`, `number`, `icon`, `minutes` | Name der Datei, Platz in der Übersicht, Symbol, ungefähre Dauer |
| `title`, `description`, `finished` | Übersicht und Schlusskarte |
| `steps[].title`, `text`, `condition` | Was tun, und wann es geschafft ist |
| `steps[].highlight` | `objectName` der Bedienelemente; das erste sichtbare bekommt den Rahmen |
| `steps[].reward`, `hint`, `hintAfterSeconds` | Lob; Hilfe, wenn es länger dauert (Vorgabe 30 s) |
| `steps[].stays` | Muss erfüllt bleiben: sonst Hinweis, kein Zurück |
| `steps[].wrongWay[]` | `when` + `text`: sanfter Hinweis bei typischen Abweichungen |

Bedingungen kennen `and`, `or`, `not`, Vergleiche, `abs` und diese Fragen (S = `last`, `chosen` oder ein Schritt-Typ wie `box`):
`bodies.count|holes|colours`, `steps.count`, `steps(box).count`, `measures.count`, `selection.count|kind`,
`step(S).exists|type|hole|colour|broken`, `step(S).<Maß>`, `body(S).width|depth|height|volume|hole|colour` und die Lage `left` bis `top`, `tool`,
`flyout`, `card`, `sketch.open|tool`, `printcheck.light`, `project.saved|exported`. Beispiel: `abs(step(box).width - 50) < 0.5`.

## Schritte
1. **Lese-Modell** (C++, `ui::MissionContext`): liefert Werte aus Dokument und Auswahl (Anzahl Körper, Typ/Werte des letzten oder gewählten Schritts,
   Farbe, ob Loch, Werkzeug aktiv). Nur lesend.
2. **Bedingungen** auswerten (Haltepunkt 1), mit Unit-Tests (wahr/falsch/Fehler in der Bedingung = Mission meldet „Mission defekt“ im Protokoll, nie Absturz).
3. **Engine:** Schritte mit `text`, `highlight` (UI-Element über `objectName` oder 3D-Element über Körper/Fläche), `condition`, optional
   `hintAfterSeconds` + `hint`, `reward` (kurzer Text), `wrongWay` (Bedingungen für typische Abweichungen + sanfter Hinweis).
   Fortschritt in den Einstellungen (AP-1.11) je Mission.
4. **Lotse** (Karte unten in der Ansicht nach Mockup): „Schritt 2/8“, Text, Hervorhebung (pulsierender Rahmen um das UI-Element), Abbrechen, Ein/Aus.
5. **Missionsübersicht** mit dezenten Abzeichen; Einstieg aus dem Erststart (AP-1.11 Haltepunkt 3) und der Startseite.
6. **Missionen 1–5** (UX §11) als Dateien; je Mission ein Testskript: Die Mission wird mit `--simulate`-Aktionen durchgespielt und muss am Ende „fertig“
   melden (neue Prüf-Aktion `expectmission:<id>,done`). Akzeptanzkriterium 2.
7. Akzeptanzkriterium 1: eine Test-Mission nur als Datei hinzufügen (im Test-Ordner), ohne Code-Änderung → läuft.

## Abnahme
So probierst du es aus: Startseite ▸ Mission „Dein erster Schlüsselanhänger“ → Lotse führt; Quader 40 statt 50 breit → sanfter Hinweis, nicht blockiert.

## Nicht tun
Keine Missionen, die Werkzeuge ausblenden (UX §11). Kein Punktesystem/Bestenliste.
