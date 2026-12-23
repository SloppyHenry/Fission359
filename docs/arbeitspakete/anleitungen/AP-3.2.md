# AP-3.2 Druckcheck

**Größe:** L, Teile a–c · **Phasendatei:** AP-3.2

## Ziel
Fission359 warnt, **bevor** gedruckt wird: nicht geschlossen, sich selbst schneidend, **Wand zu dünn** (mit Heatmap), **Überhänge** über 45°
(oder Profilwert, farbig), **Details kleiner als die Düse**, passt nicht aufs Bett, schwebende Teile, sehr dünne Spitzen. Eine Ampel fasst zusammen,
eine Liste erklärt, „Stelle zeigen“ springt hin, Lösungen werden angeboten. Läuft im Hintergrund, aktualisiert sich nach Änderungen.
500 000 Dreiecke in < 2 s.

## Voraussetzungen
AP-3.1 (Profilwerte), AP-2.11 (Analyse-Bausteine). Für Lösungen: AP-2.6 (Aushöhlen-Stärke), AP-2.5 (Fase), AP-1.6 (drehen).

## Vorher lesen
`docs/02-ux-konzept.md` §9 (Beispiel „Die Wand ist hier nur 0,3 mm dick“), §15 A Schritt 7, B Schritt 6; `docs/03-architektur.md` §8 (Embree optional),
§12; `docs/spikes/kernel-robustheit.md` („Berührung nur an Kante“).

## Zerlegung (2026-12-03)
| Teil | Inhalt | PR |
|---|---|---|
| **3.2a** | Rechenkern `checkPrintability` in `src/analysis` (ohne Qt), Golden-Tests; Abbruch-Token; Leistung | PR AP-3.2a |
| **3.2b** | Panel „Druckcheck“ (Ampel, Liste, Stelle zeigen), Texte (de/en) in `PrintCheckCard.qml`, Hintergrundlauf nach Änderungen (`PrintCheckController`) | PR AP-3.2b (gebaut) |
| **3.2b2** | Heatmap (Wandstärke, Überhang) im Renderer, Legende, Schalter „nach jeder Änderung prüfen“ als gespeicherte Einstellung | gebaut |
| **3.2c** | Testkatalog mit 20 Problemteilen (`test_printcheck_catalog.cpp`) | PR AP-3.2c (gebaut) |
| **3.2d** | Lösungen (je ein Command) | gebaut |

## Festlegungen (2026-12-03)
1. **Kein Embree**: eigener BVH (binned SAH) mit Strahl- und Paarabfrage; Embree nur per ADR, falls das Budget (500k < 2 s, Release) verfehlt wird.
2. **Grenzwerte:** Überhang > 45° von der Senkrechten (`PrintLimits::overhangDegrees`; Fläche > 1 mm² nötig, sonst kein Fund), Brücke = Unterseite
   mit Normale < 1,2° von −Z (nur Hinweis `note`, ab Fläche > 1 mm²), Mindestwand = Profil `minWall`, Düse = Profil `nozzle`.
3. **Ampel:** `error` → rot, `warning` → gelb, `note` zählt grün. Wand < Düse = rot, Wand < `minWall` = gelb. Offenes/nicht-mannigfaltiges Netz,
   Selbstüberschneidung, schwebend, zu groß und dünne Spitze/Rippe = rot; kleines Detail < Düse (z. B. die Spitze eines Kegels), Überhang und „unter dem Bett“ = gelb.
4. **Eingabe** ist das Anzeige-Netz (`geo::TriangleMesh`), Ecken werden nach Lage (1e-4 mm) verschweißt; die Analyse kennt keine Drucker, der Aufrufer
   füllt `PrintLimits` aus dem Profil.
5. **Wandstärke:** Strahl entlang −Normale vom Dreiecksmittelpunkt; nur antiparallele Treffer (Skalarprodukt < −0,85) zählen, andere (Keil/Grat) werden
   nicht als Wand gewertet. Ausgelassen werden Dreiecke, die selbst auf dem Bett liegen (nicht die Treffer darauf). Nur bei geschlossenem Netz.
6. **Spitze/Detail:** zusammenhängende dünne Dreiecke (Wand < Düse) → Gruppe; längste Ausdehnung ≤ 2 mm = „zu kleines Detail“, sonst zweitlängste
   ≤ 2 × Düse = „dünne Spitze/Rippe“, sonst „Wand zu dünn“ (rot).
7. **Schwebend:** Körper (Zusammenhang über verschweißte Ecken), dessen tiefster Punkt > 0,05 mm über dem Bett liegt und unter dem im Abstand ≤ 0,05 mm
   kein anderer Körper liegt. Startpunkte in der Luft: siehe Stand 3.2e.
8. **Selbstüberschneidung:** Kanten-durchstößt-Dreieck mit Rand, Paare mit gemeinsamer Ecke und koplanare Überlappungen werden nicht gezählt
   (Berührung an Kante/Fläche ist keine Überschneidung; Kante-an-Kante-Berührung zweier Körper meldet `nonManifold`).
9. **Texte** (Teil b): Schlüssel `printcheck.<code>` im Meldungskatalog, Deutsch und Englisch, mit Zahlen (`value`, `limit`).

## Haltepunkte (entschieden, siehe Festlegungen)
1. **Embree** (Apache-2.0, schnelle Strahlabfragen) als neue Abhängigkeit für die Wandstärke? Empfehlung: zuerst eigener BVH (Strahl-Dreieck,
   SAH-Baum) in `src/analysis`; Embree nur, wenn das Budget (500k in < 2 s) damit nicht erreicht wird – dann ADR.
2. **Grenzwerte:** Überhang 45° (Profil), Mindestwand = Profil `minWall` (Standard 2 × Düse), Details < Düse, Spitzen dünner als Düse über mehr als
   2 mm Länge. Bestätigen.

## Teil 3.2a – Analysen (rein, ohne Fenster)
In `src/analysis` auf dem **Druck-Netz** (Export-Tessellierung „Normal“):
1. Geschlossenheit/Manifold (jede Kante genau 2 Dreiecke), Selbstüberschneidung (BVH-Paare, Dreieck-Dreieck-Test).
2. Wandstärke: je Dreieck Strahl entgegen der Normalen, Treffer mit antiparalleler Normale (Skalarprodukt < −0,85) = Wand; Ergebnis je Dreieck,
   Treffer in der Bettebene ignorieren (sonst entstehen Randartefakte); schräge Treffer (keine antiparallele Normale) gesondert als „Keil/Grat“
   werten, nicht als dünne Wand.
3. Überhang: Winkel der Normalen gegen −Z; waagerechte Unterseiten über dem Bett = Brücke (eigene Kategorie); Dreiecke auf z = 0 sind Bettkontakt.
4. Schwebend: Zusammenhangskomponenten (Körper), deren tiefster Punkt > 0,05 mm über dem Bett liegt und nicht auf anderem aufliegt; lokale
   Z-Minima über dem Bett = Startpunkte in der Luft.
5. Bett: Hüllquader gegen Bauraum des Profils.
6. Kleine Details: Bereiche, deren Wandstärke < Düse; Spitzen (Fläche mit großer Krümmung) – einfache Variante: Wandstärke < Düse auf
   zusammenhängender Länge > 2 mm.
Ergebnis: `PrintReport { traffic (green|yellow|red); std::vector<Finding> findings; per-triangle values for heatmaps }`, `Finding { code, severity,
where (Punkt), numbers }`.
**Leistung:** BVH einmal je Netz; Strahlen parallel (`std::thread`/Thread-Pool), Abbruch-Token. Test mit 500k Dreiecken < 2 s (Release-Build).

## Teil 3.2b – Darstellung
1. Werkzeug/Panel „Druckcheck“ (Gruppe Prüfen): Ampel, Liste (je Fund Satz aus dem Meldungskatalog mit Zahlen: „Die Wand ist hier nur 0,3 mm dick.
   Dein Drucker (0,4-mm-Düse) kann Wände unter 0,8 mm nicht zuverlässig drucken.“), Knöpfe „Stelle zeigen“ (Kamera fährt hin, Fund leuchtet) und
   Lösung.
2. Heatmap-Overlay in der Ansicht (Wandstärke, Überhang) als Farbwerte je Dreieck (Renderer: zusätzliches Attribut oder eigener Durchgang); Legende.
   Farben je **Fläche/Dreieck**, nicht je Ecke (sonst Streifen).
3. Läuft nach jeder Neuberechnung im Hintergrund (abschaltbar in den Einstellungen); Anzeige veraltet → Hinweis „wird geprüft…“.

## Teil 3.2c – Lösungen und Testkatalog
1. Lösungen (wo möglich, je ein Command): Aushöhlen-Stärke erhöhen (wenn die dünne Wand aus `shell` stammt), „Fase statt Überhang“ (Hinweis mit
   Werkzeug-Start), Drehen (übergibt an AP-3.6, solange nicht da: Hinweis), aufs Bett legen (AP-1.6e), „zu groß fürs Bett → teilen“ (AP-3.7).
2. **Testkatalog** (Akzeptanzkriterium 1): 20 Problemteile als `.fission` in `tests/fixtures/printcheck/` (offenes Netz, Überschneidung, Wand 0,3,
   Überhang 60°, Brücke, schwebender Körper, zu groß, Kante-an-Kante, dünne Spitze, …) mit erwarteten Funden in `expected.json`. Test vergleicht.

## Abnahme
So probierst du es aus: Ablauf A Schritt 7 → alles grün. Aushöhlen mit 0,4 mm → rot, Heatmap zeigt dünne Wand, Lösung setzt die Mindestwand des Druckers (Voreinstellung 0,8 mm) → grün.

## Nicht tun
Keine Slicer-Simulation (Schichten, Stützen berechnen). Keine Festigkeitsanalyse (AP-3.6 macht nur eine Heuristik).

## Stand 3.2b (2026-12-03)
- `PrintCheckController` (Singleton `PrintCheck`): jeder sichtbare Körper wird einzeln geprüft (sie dürfen sich überlappen), „schwebend“, „zu groß“ und
  „unter dem Bett“ gelten für alle Körper zusammen (`PrintLimits::placementOnly`). Ein neuer Lauf bricht den alten ab; nach jeder Änderung
  (`sceneReady`) läuft die Prüfung neu, wenn „Nach jeder Änderung erneut prüfen“ an ist (Standard); bis dahin zeigt die Ampel gedämpft „veraltet“.
- Karte `PrintCheckCard.qml` (Menü Ansicht ▸ Druckcheck, Werkzeug-Gruppe Prüfen, Befehlssuche): Ampel, Liste (Satz mit Zahlen + Erklärung mit Düse/Mindestwand
  des Profils), „Stelle zeigen“ fährt die Kamera hin und setzt den Ring (`ProblemPlaceLayer`). Die Texte stehen mit `qsTr` in der Karte (Katalog-Eintrag
  je `code`); `check_translations` prüft sie.

## Stand 3.2c (2026-12-03)
- **Testkatalog als Code statt `.fission`:** 20 Teile (Fehlerteile als Handnetze, runde Teile aus dem Kernel: Zylinder, Kugel, Rohr 0,3/2 mm, Kegel), je mit erwarteter
  Menge an Funden und Ampel; der Test vergleicht beides genau. Grund: ein Netz-Test braucht keine Dokumentdatei und jeder Fall steht in einer Zeile. Eine
  `.fission`-Fassung (mit `expected.json`) bleibt möglich, sobald der Druckcheck auf Dokumentebene getestet wird.
- Gelernt: zusammengefallene Dreiecke (Pol einer Kugel, Spitze eines Kegels) zählen nicht für die Kanten (sonst „nicht-mannigfaltig“ bei jeder runden
  Form); ein Körper ruht auf einem anderen, wenn irgendwo unter seiner untersten Fläche (Raster 8×8) ein anderer liegt; „kleines Detail“ ist gelb.
- „Kante-an-Kante“ und Körper-an-Körper gelten nur für ein Netz; die Oberfläche prüft jeden Körper einzeln, dort tritt das nicht auf.

## Stand 3.2b2 (2026-12-23)
- Umschalter in der Karte: Aus (Voreinstellung) · Wandstärke · Überhang. Mit der Karte verschwindet die Färbung. Der Umschalter wird nicht gespeichert.
- **Gezeichnet wird das geprüfte Netz** (`render::HeatBody`, eine Farbe je Dreieck, eigene Ecken), nicht das Anzeige-Netz. `shapeVersion` sagt, zu welcher
  Form es gehört; passt sie nicht zu jedem gefärbten Körper der Ansicht (geändert, ausgeblendet), sind alle Körper einfarbig neutral. Solange die
  Heatmap an ist, färbt keine Auswahl und kein Schatten die Flächen um; Kanten der Auswahl bleiben.
- **Stufen statt Verlauf**, Farben `heat-*` aus dem Design-System; ein Test prüft den Abstand auch bei Rot- und Grünblindheit. Wand: bis Düse · unter
  Mindestwand · bis zum Doppelten · darüber · nicht gemessen. Überhang: über 45° · Brücke · bis 45° · auf dem Bett. Die Legende nennt Grenzwerte und
  Anteil an der Oberfläche.
- **Grenzwerte mit 0,02 mm Spielraum** (`kWallSlack`, `wallClass`), für Funde und Farben gleich: eine Wand genau so dünn wie die Düse ist rot, eine
  Wand genau in Mindeststärke ist grün. Vorher entschied die letzte Nachkommastelle.
- Ein anderer Drucker macht das Ergebnis veraltet. „Nach jeder Änderung erneut prüfen“ steht in den Einstellungen (`printCheckAutomatic`).

## Stand 3.2d (2026-12-23)
- Je Fund höchstens **ein** Lösungsknopf, nur wenn die Lösung sicher passt; sonst erklärt die Karte nur. Bei veraltetem Ergebnis ist der Knopf aus.
  Nach einer Lösung wird immer neu geprüft, auch ohne „nach jeder Änderung“.
- **Zu dünne Wand** → „Wand auf … setzen“ (Mindestwand des Druckers). Nur wenn genau ein Aushöhlen-Schritt Innenflächen an der dünnen Stelle hat, der
  Messwert zu seiner Wand passt (± 0,03 mm) und dort eine einfache Zahl steht (keine Formel, kein benanntes Maß).
- **Schwebend / unter dem Bett** → „Aufs Bett legen“. Nicht bei losen Teilen innerhalb eines Körpers, nicht bei einer Formel in der Höhe und nicht, wenn
  ein anderer Körper im Weg ist oder den Körper berührt (Vergleich der Hüllquader).
- **Überhang** → „Beste Lage suchen“ öffnet die Druckausrichtung. **Zu groß** → „Für den Druck teilen“, nur wenn ein Körper allein zu groß ist und
  exakte Flächen hat.
- Keine Lösung: offenes Netz, Selbstüberschneidung, Spitze, kleines Detail, Brücke. „Fase statt Überhang“ wurde nicht gebaut: welche Kante gemeint ist,
  lässt sich nicht sicher bestimmen.

## Stand 3.2e (2026-12-23)
- **Beginnt in der Luft** (`startsInAir`, gelb, ein Fund mit Anzahl): eine örtlich tiefste Stelle über dem Bett, obwohl der Körper unten aufliegt. Sie zählt,
  wenn sie nach unten schaut, von dort mehr als 0,2 mm allein nach oben wächst und nichts innerhalb von 0,05 mm darunter liegt.
  Bohrungen von der Seite, Brücken und waagerechte Arme sind kein Fund. Ausgewertet wird der Lauf über alle Körper zusammen: ein Zapfen, der auf einem anderen Körper
  steht, wird gehalten. Kein Lösungsknopf, die Karte erklärt nur.
- **Nur zusammen zu groß** (`tooLargeTogether`, gelb): jeder Körper passt für sich, alle nebeneinander nicht. Der Satz verweist auf „Auf dem Druckbett anordnen“
  beim Export. Rot bleibt es, wenn ein Körper allein zu groß ist.
- Der Testkatalog hat 27 Teile. Fenster-Tests: `app_printcheck_orient`, `app_printcheck_split` (Lösung aus der Karte bis zum Ergebnis, mit Rückgängig).
