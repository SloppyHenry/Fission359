# AP-2.7 Bohrungen, Gewinde und Schraubverbindungen

**Größe:** L, Teile a–d · **Phasendatei:** AP-2.7

## Ziel
Ein **Bohrungs-Assistent** in Alltagssprache: „Für Schraube M3 … M10“, „Holzschraube 3–6 mm“, Durchgangsloch, Senkkopf, Zylinderkopf (Senkung),
Kernloch für Gewinde, **Einschmelzmutter**, **Mutternfalle** (Sechskant-Tasche, auch seitlich einschiebbar). Maße kommen aus Normtabellen.
**Echte Gewinde** (metrisch, Bolzen und Mutter) als Geometrie mit Druckspiel, oder „kosmetisch“ für die Anzeige. Lochkorrektur für den Druck aus
dem Druckerprofil, erklärt. Platzieren per Klick auf eine Fläche, Abstandsmaße zu Kanten, mehrere Löcher in einem Schritt.

## Voraussetzungen
AP-2.3, AP-2.10 (Fläche als Verweis), AP-1.6d (Abstandsmaße, hier auf Flächen übertragen), für die Lochkorrektur AP-3.1 (sonst fester Standard 0,2 mm
mit Hinweis, und Nachzug in 3.1).

## Vorher lesen
- `docs/02-ux-konzept.md` §2.2 (Bohrung: Durchmesser- und Tiefen-Griff), §15 B Schritt 4 („Senkkopfschraube 4 mm (Holz)“)
- `docs/03-architektur.md` §6 (Druck-Toleranzen), §9 (`resources/`)
- `tests/geometry/test_sweeps.cpp` (Gewinde per Wendel-Sweep: gültig, aber 0,5–2 s → Hintergrund; für die Anzeige vereinfacht)

## Haltepunkte
1. **Normtabellen-Umfang:** Empfehlung: ISO 273 (Durchgangslöcher fein/mittel/grob), ISO 10642 (Senkkopf Innensechskant), DIN 7991 (alt, gleich),
   ISO 4762 (Zylinderkopf, für Senkungen), ISO 4032 (Muttern, Schlüsselweite/Höhe), Kernlochtabelle M2–M12, Holzschrauben (Kopf 90°, Ø 3–6),
   Einschmelzmuttern **gängige Händlermaße** (M2, M2.5, M3, M4, M5 je kurz/lang; Quelle im Kommentar). Werte selbst abtippen und prüfen; Quellen
   nennen. Bestätigen, dass Normwerte (Fakten, keine geschützten Texte) so übernommen werden dürfen.
2. **Gewinde-Spiel:** Empfehlung: Standard 0,2 mm radial für FDM (aus Druckerprofil, AP-3.1), einstellbar.

**Festlegungen (Orchestrierung, 2026-11-12):** Haltepunkt 1 → Normwerte sind Fakten und werden mit Quellenangabe übernommen. Die
Tabellen liegen als feste C++-Daten in `src/features` (`hole_tables.h`), nicht als JSON in `resources/`: kein Dateizugriff zur Laufzeit
(auch im Browser), Prüfung durch Unit-Tests statt Schema. Einschmelzmuttern und Holzschrauben folgen mit belegter Händler-/Normquelle.
Haltepunkt 2 → 0,2 mm radial, wie empfohlen.

## Teil 2.7a – Datentabellen
**Gebaut (2026-11-12):** metrische Schrauben M2–M12: Steigung, Kernloch, Durchgang fein/mittel/grob (ISO 273), Zylinderkopf (ISO 4762),
Senkkopf 90° (ISO 10642), Mutter (ISO 4032); `findMetricScrew`, `clearanceDiameter`, `hexCornerWidth`.

`resources/holes/*.json` (Schema mit Validierung, Test, der jede Datei gegen das Schema prüft): je Eintrag Name (Schlüssel für die Übersetzung),
Durchmesser, Senkung (Winkel, Ø), Kopfhöhe, Kernloch, Steigung, Quelle. Werte als Zahlen in mm. Zugriff über `src/features` (Laden beim Start,
an die Feature-Typen gereicht – kein globaler Zustand).

## Teil 2.7b – Bohrung als Feature
**Zerlegt:** 2.7b1 (gebaut) = Kern `GeometryKernel::makeHoleTool(HoleToolSpec)`: Werkzeug eines Lochs (plain, counterbore, countersink
90°, nutTrap) auf dem Ursprung, Achse +Z, `above` über der Fläche; Flächen `top`, `bottom`, `wall`, `headWall`, `headFloor`, `countersink`,
`nutWall[1..6]`, `nutFloor`; Golden-Volumen. 2.7b2 = Schritt `hole` (Fläche als Verweis, Punkte, Abziehen).
1. Feature-Typ `hole`: Eingang Körper, `refs["face"]` (ebene Fläche), Punkte auf der Fläche (Liste von (u,v) in Flächen-Koordinaten, als Werte
   `p1u`, `p1v`, … oder eigene Struktur – Muster mit AP-2.1-ADR abstimmen), Wörter `kind` (through | counterbore | countersink | tapDrill | insert |
   nutTrap), `standard` (Tabellen-Schlüssel), Werte `depth` (oder „durch“), `correction`.
2. Geometrie: Profil je Art (Rotationsprofil: Zylinder + Senkung) per `revolve` und `subtract`; Mutternfalle: Sechskant-Prisma, seitlich: Prisma
   bis zur Kante verlängert. Namen `F<n>/hole/wall[i]`, `countersink[i]`, `bottom[i]`.
3. Lochkorrektur: Durchmesser + Korrektur aus Profil; Erklärung im Panel („+0,2 mm, damit die Schraube nach dem Druck passt – Wert aus deinem
   Druckerprofil“).
4. Golden: gegen die eigene, geprüfte Normtabelle (Akzeptanzkriterium 2), z. B. Durchgangsloch M3 „mittel“ (ISO 273: Ø 3,4) und Senkung für
   ISO 10642 M4 (90°). Die Zahlen in dieser Anleitung sind nur Beispiele; maßgeblich ist die Tabelle mit Quellenangabe. Volumen nach Formel.

## Teil 2.7c – Assistent und Bedienung
1. Werkzeug „Bohrung“: Klick auf ebene Fläche setzt ein Loch (Vorschau folgt dem Zeiger, Fangen an Flächenmitte/Kantenmitten), weitere Klicks
   weitere Löcher im **selben** Schritt, Enter beendet. Abstandsmaße zu den Kanten der Fläche (Logik aus AP-1.6d auf 2D übertragen) – Klick und Tippen.
2. Panel/Assistent als Liste mit Alltagssprache: „Wofür ist das Loch?“ → Schraube (M2–M10) | Holzschraube | Einschmelzmutter | Mutter einlegen |
   Nur ein Loch (Ø frei); dann Kopfform (Senkkopf, Zylinderkopf, durch). Bilder je Option (kleine Zeichnung im Stil des Mockups).
3. Griffe: Durchmesser (Ring), Tiefe (Pfeil) am Loch (UX §2.2); bei Normlöchern ändert der Griff die Norm-Größe stufenweise (M3 → M4).
4. Regel 10: Synonyme „bohren“, „schraube“, „loch“, „senkkopf“, „mutter“, „gewindeeinsatz“, „insert“, „screw“, „drill“, „countersink“.
5. Ablauf B Schritt 4 als UI-Test.

## Teil 2.7d – Gewinde
1. Feature-Typ `thread`: Eingang Körper, `refs["face"]` (Zylinderfläche: außen = Bolzen, innen = Mutter), Wörter `standard` (M3…M12, Steigung aus
   Tabelle), `mode` (real | cosmetic), Werte `length`, `clearance`.
2. Echt: Wendel-Sweep des ISO-Profils (60°), Spiel radial abziehen/zugeben; **Hintergrund** (0,5–2 s), Anzeige bis dahin kosmetisch (Textur/
   Linienmuster). Kosmetisch: Zylinder bleibt, Darstellung zeigt Gewinde, Export ohne Gewinde (Hinweis beim Export).
3. Golden: M8 Bolzen 20 mm → Volumen in einem engen, berechneten Bereich (Kernvolumen < V < Außenvolumen), gültig, eine Wendelfläche.
4. **Druckprüfung (Akzeptanzkriterium 1):** Testteile als `.fission` + 3MF in `tests/fixtures/print/` (M3-Durchgang, M3-Einschmelzmutter, M8 Bolzen
   + Mutter). Testdruck auf P1S und MK4; Fotos in den PR. Bis dahin Kriterium offen lassen.

## Teil 2.7e – Echte Gewinde
**Gebaut (2026-11-30):** Schritt `thread` (Eingang Körper, `refs["face"]` = Zylinderfläche, Wort `threadSize` M2…M12, Wert
`clearance`, Standard 0,2 mm radial). Außenfläche eines Zapfens → Bolzen, Wand eines Lochs → Mutter (aus der Flächenrichtung).
Kern: `GeometryKernel::roundFace` (Achse, Radius, Länge, außen/innen) und `makeThreadTool(ThreadToolSpec)`: Rille des
ISO-68-1-Grundprofils (60°) als Wendel-Sweep, um das Spiel verschoben; dazu beim Bolzen ein Rohr, das die Spitzen auf
d/2 − Spiel abdreht, bei der Mutter ein Kern, der das Loch auf D1/2 + Spiel öffnet; an beiden Enden der Fläche flach
abgeschnitten (greift nie in den restlichen Körper). Flächenrollen `flank[i]`, `crest[i]`, `end[i]`.
Passt die Fläche nicht zur Größe (Zapfen d − 0,4 … d + 0,2; Loch D1 − 0,4 … Kernloch + 0,4), meldet der Schritt
`kernelRejected`/`threadSize` mit der passenden Größe (`suggestedNominal`), nie ein Gewinde in die Luft.
Werkzeug „Gewinde“ im Körper-Menü und in der Befehlssuche, Größenknöpfe im Panel. Golden: M8-Bolzen und M8-Mutter gegen
die Volumenformel (Pappus, ganze Steigungen, 2e-3). Testteile: `tests/fixtures/print/` (M3-Durchgangsloch, M8-Bolzen,
M8-Mutter; `.fission` + 3MF, neu schreiben mit `fission_unit_tests "[.generate-print-parts]"`).

**Gebaut (2026-12-03, AP-2.7f, Lochkorrektur):** Wert `correction` am Schritt `hole` (Standard 0 = Tabellenmaß, 0…2 mm); die Geometrie
addiert ihn zu Durchmesser, Kopf-Ø und Schlüsselweite (nur wo sie gesetzt sind). „Bohrung“ und der Schraubenwähler tragen die Lochkorrektur
des Druckerprofils ein (`DocumentModel::currentPrinter().holeCorrection`, Standard 0,2 mm); die Tabellenmaße bleiben unverändert, so liest
`holeScrewOf` weiter die Schraube zurück. Alte Dateien ohne den Wert laufen unverändert (Standard 0). Erklärung im Panel. Golden:
Volumen gegen die Formel mit 0,2 mm, Senkung, ungültige Werte.

**Gebaut (2026-12-03, AP-2.7g, Griffe):** Bohrung: Pfeil für die Tiefe am Lochgrund, vier Griffe für den Durchmesser am Rand (je halber
Weg, `travel` 0,5). Die Lage steht in versteckten Werten `anchor…` (Flächenmitte, Richtung nach außen, die beiden Flächenrichtungen), die
„Bohrung“ beim Anlegen einträgt; Griffe folgen `u`, `v` und der Korrektur. Ohne diese Werte (ältere Schritte) keine Griffe. Das Gewinde
hat nur Größe und Spiel, aber keine Länge oder Tiefe zum Ziehen: **keine Griffe** (Festlegung), das Spiel bleibt Zahlenfeld.

**Offen:**
- Länge/Auslauf des Gewindes (dann auch ein Griff dafür).
- Druckprüfung auf P1S und MK4 (Akzeptanzkriterium 1); Testteil Einschmelzmutter M3 folgt mit der Händlertabelle.
- Gewinde nur auf einem Teil der Fläche (Länge), Gewindeauslauf/Fase am Anfang, kosmetische Darstellung.
- Ein-Klick-Lösung in der Meldung („M8 nehmen“) statt Hinweis aufs Panel.
- Berechnung dauert je nach Größe 1–3 s; sie läuft wie jede Neuberechnung im Hintergrund.

## Abnahme
So probierst du es aus: Platte, Bohrung ▸ „Schraube M4 ▸ Senkkopf“, zwei Klicks auf die Fläche → zwei Senklöcher; Abstand zum Rand anklicken,
`10` tippen. Zylinder, Gewinde M8 → nach kurzer Zeit echtes Gewinde.

## Nicht tun
Keine zölligen Gewinde (später). Keine Normtexte kopieren, nur Zahlen.

## Folgearbeit aus AP-2.10: Namens-Szenarien nachziehen
Sobald Bohrungen Verweise nutzt (`FeatureDraft::refs`, `ExecuteInput::refs`), gehören seine Szenarien in die Produkt-Suite
`tests/unit/naming/` (Vorbild: `test_scenarios.cpp`, die Szenarien des Prototyps in `tests/naming/test_scenarios.cpp` und `test_evil.cpp`
mit denselben Erwartungen) und in die Zufallsprobe (`test_random.cpp`). Der Test-Schritt `markFace` (`refs_support.h`) wird dabei durch den
echten Schritt ersetzt. Ein Schritt ohne Namens-Vertrag (alle erzeugten Flächen benennen, `ElementHistory` liefern) wird nicht aufgenommen.
