# ADR-0015: Freie Körper (Netze) im Feature-Graph

- **Status:** angenommen
- **Datum:** 2026-12-04
- **Arbeitspaket:** AP-4.1 (Teil a)

## Kontext
Importierte Netze (STL, 3MF, OBJ) und Ergebnisse von Verschmelzen oder Verformen haben keine exakten Flächen. Sie sollen trotzdem
vollwertige Körper sein: verschieben, drehen, färben, kombinieren, exportieren (UX §6). Der Feature-Graph kennt bisher nur
präzise Körper (`geo::Solid`, B-Rep, ADR-0008).

## Optionen
1. **Netz in B-Rep wandeln** (jedes Dreieck eine Fläche). · Ein Körpertyp. · Riesige, langsame Körper; Rundungen und Löcher
   würden an Dreiecksflächen scheitern; täuscht Präzision vor.
2. **Zweiter, undurchsichtiger Körpertyp `geo::MeshBody`** neben `Solid`; das Ergebnis eines Schritts ist
   `std::variant<Solid, MeshBody>`. · Klare Trennung, ehrliche Fähigkeiten, Manifold rechnet robust. · Operationen müssen den
   Typ beachten.

## Entscheidung
**Option 2.**
- `MeshBody` ist wie `Solid` undurchsichtig und billig zu kopieren (geteilte, unveränderliche Daten); intern ein
  `manifold::Manifold`. Manifold bleibt in `fission_geometry_mesh` (Schichtregel).
- Schnittstelle `geo::MeshKernel` in der GAL (`mesh_body.h`): aus Dreiecken erzeugen (Doppelpunkte werden verschmolzen, nicht
  geschlossene Netze werden mit `invalidInput`/„notManifold“ abgelehnt), transformieren, Boolean, Bericht (Volumen, Fläche, Hülle),
  Dreiecke, Anzeigenetz.
- Gemischte Operationen (präzise + frei) tessellieren den präzisen Eingang mit Export-Qualität (0,01 mm) und rechnen in
  Manifold; das Ergebnis ist frei (Teil b).
- Netze haben keine Flächennamen. Das Anzeigenetz kennt eine Fläche (Nr. 1); „Bereiche“ (Dreiecksgruppen mit Herkunft) kommen
  mit Teil b. Verweise auf Elemente freier Körper sind nicht erlaubt; Werkzeuge, die exakte Kanten brauchen, werden mit Begründung
  ausgegraut (Teil b3).
- Netz-Körper liegen im `.fission`-Container als Asset (Inhaltsprüfsumme), `document.json` verweist nur darauf (Teil b1).
- Reparatur beim Import (Teil c): Manifold-Konstruktion, kleine Löcher (≤ 64 Randkanten) schließen, Normalen vereinheitlichen,
  sonst ablehnen mit Bericht. Keine neue Bibliothek.

## Folgen
- Teil a liefert nur die GAL-Schnittstelle und die Manifold-Umsetzung mit Tests; Core, Dateiformat und UI folgen in b–d.
- Freie Körper sind nie exakter als ihr Netz; Umwandlung Netz → exakte Flächen ist ausdrücklich nicht vorgesehen.

## Umsetzung Teil b1 (2026-12-04)
- Statt eines `std::variant` tragen `FeatureOutput`, `BodyResult` und der Neuberechnungs-Speicher neben `solid` ein Feld `mesh`
  (`geo::MeshBody`); genau eines von beiden ist gefüllt, `isFree()` sagt welches. Das ist gleichwertig, ändert aber keine der gut
  200 Stellen, die `solid` lesen; sie sehen bei freien Körpern ein leeres `Solid` (der OCCT-Kern lehnt das mit einem Fehler ab).
- Schritt-Typen sagen mit `acceptsFreeBodies()` (Standard: nein), ob sie freie Eingänge verstehen. Sonst setzt die
  Neuberechnung den Fehler `inputFreeForm` (Meldung im Katalog), nie ein leeres `Solid` in den Kern.
- Freie Ergebnisse haben keine Flächennamen und keine Namensprüfung; der Netz-Kern liefert nur geschlossene Netze.
- Die Anzeige tesselliert freie Körper über `MeshKernel::tessellate`, ohne Fangpunkte und ohne feinere Stufen.
- Dateiformat 8: Netze liegen als Datei `*.fmesh` in `assets/` (eigenes verlustfreies Binärformat, `geo::encodeMeshFile`, Doubles in mm);
  der Schritt `importMesh` nennt sie im Wort `asset`. Die Importer (STL/OBJ/3MF, Teil c) wandeln in dieses Format um.

## Umsetzung Teile b2 und b3 (2026-12-22)
- `combine` rechnet mit Netzen, sobald ein Eingang frei ist; sonst exakt wie bisher. Präzise Eingänge kommen über
  `geo::meshOfSolid` ins Netz (0,01 mm, 5°, Koordinaten als `double`). Live-Löcher (`reconcileCuts`) gehen denselben Weg und auch
  durch freie Körper ganz hindurch.
- `importMesh` hat dazu `scale` (eine Zahl für alle Richtungen, Regel 11), `rotX/Y/Z` und `anchorX/Y/Z`. Der Anker ist der
  Drehpunkt: die Mitte des Netz-Hüllquaders in mm, nach der Einheit und vor `scale`. Er wird beim Import geschrieben und nicht
  im Panel gezeigt. Alte Schritte ohne diese Werte verhalten sich wie vorher (Standardwerte), die Formatnummer bleibt.
- Die Schritt-Nummer in der Begründung ausgegrauter Werkzeuge ist der erste Schritt, der einen präzisen Körper mit einem freien
  vereint hat. Kam der Körper aus einer Datei, entfällt der Tipp.
- „Bereiche“ (Dreiecksgruppen mit Herkunft) sind noch nicht gebaut; das Anzeigenetz hat weiter eine Fläche.

## Umsetzung Teile c1 bis c3 (2026-12-22)
- Gespeichert wird das **reparierte** Netz, nicht die Datei: ein Projekt rechnet immer mit denselben Dreiecken, auch wenn die
  Reparatur später besser wird.
- Reparatur in der GAL ohne Kernel (`healMesh`): fast gleiche Punkte an offenen Rändern verbinden (bis 1/100000 der Größe), doppelte
  Dreiecke entfernen, Dreiecke nach außen drehen (Hohlräume bleiben Hohlräume), Lücken bis 64 Kanten mit kleinster Fläche schließen.
  Danach prüft der Netz-Kern. Teile, die ineinander stecken, werden mit ihm zu einer Haut vereinigt; sonst zählte das Volumen doppelt.
- Abgelehnt wird mit Anzahl: zu große Lücken (`open`) oder Kanten ohne klares Innen und Außen (`tangled`).
- **Löcher in großen Netzen:** `reconcileCuts` rechnet im UI-Thread und berechnete dabei jeden Schnitt mit. Bei 498.000 Dreiecken stand
  die Oberfläche beim Ziehen bis zu 390 ms still. Die Umwandlung präziser Körper in Netze war daran mit 3 ms kaum beteiligt; sie zwischenzuspeichern
  hätte nichts geändert. Jetzt lässt `reconcileCuts` die Schnitte freier Körper am Ende des Rezepts aus und prüft ein Loch gegen den
  Körper vor seinen Schnitten; eingelesene Netze übernimmt es aus der Neuberechnung (`RecomputeCache::learn`). Danach höchstens 47 ms.
  Das Ergebnis selbst rechnet weiter der Hintergrund-Thread, bei dieser Größe folgt es dem Ziehen mit Verzögerung.
- Der Speicher der Neuberechnung ist zusätzlich auf 8 Millionen Dreiecke begrenzt, sonst bliebe jede Zwischenstellung eines Lochs im
  Speicher. Eingebettete Dateien zählen mit ihrem Inhalt, nicht nur mit dem Namen: Nach einem Rückgängig kann derselbe Name eine andere
  Datei sein.
- 3MF liest lib3mf (schon Abhängigkeit des Exports); das Inhaltsverzeichnis des ZIP wird vorher auf Größe geprüft.

## Umsetzung Teil d (2026-12-22)
- STEP nimmt freie Körper **nicht** auf. Als Netz aus vielen kleinen Flächen wäre die Datei riesig und sähe in anderen Programmen wie ein
  exakter Körper aus, ohne es zu sein. Die Export-Karte sagt vorher, welche Körper fehlen, und bietet 3MF an.
- Die Schnittfläche rechnet der Netz-Kern (`MeshKernel::section`): Körper so drehen, dass die Ebene liegt, dann schneiden und füllen.
- Auf freien Körpern wird nichts Einzelnes gemessen. Das Anzeigenetz hat eine Fläche für alles; eine Zahl dazu wäre falsch (Regel 6).
