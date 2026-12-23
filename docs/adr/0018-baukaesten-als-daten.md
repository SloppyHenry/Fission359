# ADR-0018: Baukästen als Daten

- **Status:** angenommen
- **Datum:** 2026-12-23
- **Arbeitspaket:** AP-5.8

## Kontext
Ein Baukasten führt durch die Entscheidungen für ein Objekt (Form → Rand → Text → …). Neue Baukästen sollen ohne neuen Code
entstehen. Alles bleibt ein gewöhnliches Rezept (Regel 3), und eigene Änderungen gehen nie still verloren.

## Optionen
1. **Je Baukasten ein Stück Code.** · Frei. · Jeder Baukasten braucht Entwickler:innen, Übersetzungen und eine neue Fassung.
2. **Skriptsprache in der Datei.** · Mächtig. · Schwer zu prüfen, Sicherheitsfrage bei fremden Dateien, zweite Rechenwelt.
3. **Datendatei mit wenigen festen Operationen.** · Prüfbar, übersetzbar, ungefährlich. · Was die Operationen nicht können, geht nicht.

## Entscheidung
**Option 3.** Format: `resources/kits/schema.json`, Lader `src/io/src/kit_file.cpp`, Prüfung `core::kitProblems`.

- **Operationen:** `addStep`, `removeStep`, `setValue` (Wert eines Schritts oder Maß des Baukastens), `setText`, `placePart`, `setColour`.
  `placeMotif` ist für die Motive vorgesehen und wird bis dahin abgelehnt. Formeln sind die der Zahlenfelder.
- **Beschreibend, nicht schrittweise:** Alle gewählten Optionen ergeben zusammen einen Plan (Rolle → Schritt mit Werten). Angewendet wird nur der
  Unterschied zum letzten Stand. Deshalb ist die Reihenfolge der Klicks egal, und jede Option ist ein Undo-Schritt aus gewöhnlichen Commands.
- **Rollen** („background“, „rim“) verbinden Schritte mit dem Baukasten. Gleicher Schritt-Typ: Der Schritt bleibt, nur Werte ändern sich. Anderer
  Typ: neuer Schritt an derselben Stelle.
- **Zustand in der Gruppe** (`KitState`, Dateiformat 13): Kennung, Fassung, Zufallszahl, Wahl je Entscheidung, Texte, Namen der Maße, Rollen mit den
  Werten, wie der Baukasten sie hinterließ. Weicht ein Wert davon ab, ist die Rolle „von dir angepasst“. Eine Option, die genau so einen Wert ändern
  oder den Schritt ersetzen würde, tut nichts und fragt in der Leiste. Werte, die keine Option nennt, rührt der Baukasten nie an.
- **Tippen fragt nie:** Neuer Text ersetzt nur den Text selbst. Andere von Hand geänderte Werte, eigene Farben und gelöschte Schritte bleiben, wie sie
  sind. Erst eine Option fragt oder holt einen gelöschten Schritt zurück, dann samt den gelöschten Schritten, die an ihm hängen.
- **Maße folgen derselben Regel** wie Werte von Schritten. Ihr Wert in der Datei ist eine Zahl; Formeln mit anderen Maßen lehnt der Lader ab.
- **Letzter Schritt `place`:** Er trägt die Lage des fertigen Objekts und gehört der Person. Sein Körper bleibt derselbe, deshalb hält alles, was
  danach gebaut wurde.
- **Texte** stehen in der Datei, Deutsch und Englisch Pflicht. Fehler stehen mit Fundstelle im Protokoll; der Baukasten erscheint dann nicht.
- **Fehlt der Baukasten beim Öffnen,** bleibt die Gruppe eine gewöhnliche Gruppe, ihr Zustand bleibt gespeichert.

- **Drucker:** `requires` nennt, was eine Option vom Drucker braucht, `tip` den Ausweg. Nicht erfüllt heißt ausgegraut und erklärt, nie versteckt.
- **Vorschau:** Jede Kachel ist das eigene Modell mit dieser Option, gerechnet mit demselben `applyKit` auf einer Kopie im Hintergrund.
- **Würfel:** fester Zufallsgenerator (SplitMix64) statt der Verteilungen der Standardbibliothek, die je Plattform andere Zahlen liefern. Angepasste und
  verschlossene Schritte bleiben außen vor, deshalb fragt ein Wurf nie; Optionen mit `"dice": false` würfelt er nie. Kommt eine Option dazu, ergibt ein alter Code womöglich etwas anderes.

## Konsequenzen
- Ein neuer Baukasten ist eine JSON-Datei in `resources/kits/`; die Tests prüfen jede Datei und jede Option.
- Ein Baukasten kann nur, was vorhandene Schritte und Bausteine können.
- **Revisionskriterium:** Brauchen mehrere Baukästen dieselbe Umgehung, kommt eine neue Operation dazu, keine Skriptsprache.
