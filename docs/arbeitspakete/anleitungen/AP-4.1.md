# AP-4.1 Freie Körper (Netze) als vollwertige Körper

**Größe:** L, Teile a–d · **Phasendatei:** `phase-4-spielwiese.md`, AP-4.1

## Ziel
Netz-Körper (STL/3MF/OBJ-Import, später Ergebnisse von Verschmelzen und Verformen) sind vollwertige Körper: verschieben, drehen, färben, mit präzisen
Körpern kombinieren (automatisch über Tessellierung), exportieren. Beim Import werden kaputte Netze repariert oder verständlich abgelehnt. Ein Badge
„frei geformt“ erklärt den Unterschied; Werkzeuge, die exakte Kanten brauchen, sind ausgegraut **mit Begründung**. Typischer Fall: STL von Printables
importieren, Loch hinzufügen, Namen gravieren.

## Voraussetzungen
AP-1.7 (Kombinieren), AP-1.10 (Dateien, Assets).

**Übernommen aus AP-1.10:** Der Import von STL/3MF wurde dorthin verschoben (Entscheidung 2026-10-25). Dieses AP baut ihn: Menü Datei ▸ „Importieren…“ gibt es noch nicht, der Export (`src/io/include/fission/io/export.h`, 3MF mit lib3mf) steht und lässt sich zum Wiedereinlesen im Test benutzen; `BodyKind::free` und `SaveExtras`/`assets/` im `.fission`-Container sind für Netze vorbereitet (Netz-Körper gehören nach `assets/`, nicht in `document.json`).

## Vorher lesen
- `docs/02-ux-konzept.md` §6 (präzise und frei: ein Modell; verbindlich), §7.3 (Auflösung freier Körper)
- `docs/03-architektur.md` §4 (GAL: `Mesh`, gemischte Booleans über Manifold), §8 (Manifold Apache-2.0), `cmake/FissionLayers.cmake` (Manifold nur in
  `fission_geometry_mesh`)
- `tests/geometry/test_manifold.cpp` (AP-0.5 Gegenprobe)
- `src/core/include/fission/core/document.h` (`BodyKind::free` gibt es schon als Wert)

## Zerlegung (2026-12-03)
Jedes Teilpaket ein PR mit grüner CI; Reihenfolge a → b1 → b2 → b3 → c1 → c2 → c3 → d (b3 und c1 können parallel laufen: verschiedene Dateien).
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | `geo::MeshBody`, `MeshKernel`, Manifold-Umsetzung, Golden (Würfel − Kugel) | M |
| **b1** | Ergebnis-Variante `Solid`/`MeshBody` im Core, Neuberechnung, Cache, Anzeige; Dateiformat: Netz nach `assets/` (Roundtrip- und Migrationstest) | M |
| **b2** | `combine` mit gemischten Eingängen, Badge „frei geformt“ in Liste und Panel | S |
| **b3** | Ausgegraute Werkzeuge mit Begründung aus dem Meldungskatalog (Schritt-Nummer eingesetzt) | S |
| **c1** | Leser STL (binär/ASCII) und OBJ, Menü Datei ▸ Importieren, Schritt `importMesh`, Einheit/Hinweis „War das in Zoll?“ | M |
| **c2** | Leser 3MF (Farben, mehrere Objekte), Netz-Reparatur im Hintergrund (abbrechbar) mit Berichtskarte | M |
| **c3** | Testkatalog 20 STL-Dateien mit `expected.json` | S |
| **d** | Export freier Körper, STEP-Hinweis, UI-Test Remix (STL → Loch → Undo) | S |

**Stand (2026-12-22):** alle Teile a bis d sind gebaut.

**Aus b2/b3 für die folgenden Teile:**
- **Muster, Spiegeln und Teilen** nehmen freie Körper noch nicht an und sind ausgegraut mit Begründung.
- „Bereiche“ (Dreiecksgruppen mit Herkunft) fehlen noch; erst nötig, wenn Farben je Bereich oder deren Auswahl gebraucht werden.
- Beispieldatei für Tests: `tests/fixtures/files/v8/free_body.fission`; Fenster-Tests `app_free_body*`.

**Aus c1 bis c3 für die folgenden Teile:**
- **Leser** in `src/io`: `importMeshFile` (`mesh_import.h`) liest STL, OBJ und 3MF, repariert mit `geo::healMesh` (GAL) und prüft mit dem Netz-Kern.
  Jeder Körper wird eine eigene `*.fmesh`-Datei und ein Schritt `importMesh`; alles zusammen ist ein Schritt im Verlauf.
- **Grenzen:** 1 GB je Datei, 10 Millionen Dreiecke, 200 Körper (mehr werden einer), 3MF entpackt höchstens 2 GB, Koordinaten bis 10 km.
- **Lage:** Der Import steht als Ganzes in der Mitte des Druckbetts, die Teile behalten ihre Lage zueinander.
- **Einheit:** `unit` kennt dazu `m` und `um` (1000-mal kleiner). `DocumentModel::setMeshUnit` rechnet Lage und Anker im selben Schritt um.
- **3MF:** Ein Körper hat eine Farbe (die häufigste). Farben, die Slicer nur in eigenen Zusatzdateien ablegen, werden nicht gelesen. OBJ-Farben
  (`.mtl`) auch nicht.
- **Testkatalog:** `tests/fixtures/stl` mit `expected.json`; alle Formen berechnet `scripts/tools/make_stl_fixtures.py`. Abweichend von Festlegung 3
  sind keine fremden Modelle dabei; echte Dateien aus dem Netz sind damit noch nicht belegt.
- **Große Netze:** Messung mit `fission_unit_tests "[.performance]"` (498.000 Dreiecke): Import 1,8 s im Hintergrund, Oberfläche beim Ziehen
  eines Lochs höchstens 47 ms am Stück beschäftigt. Offen: das Ergebnis des Schnitts braucht dort etwa 0,3 bis 0,5 s je Stellung.
- **Fenster-Tests:** `import:/pfad/datei.stl[,code]` in `--simulate`; `app_import_mesh_*`.

**Aus d für folgende Pakete:**
- `DocumentModel::ExportBody` ist der eine Weg nach außen: `isFree()`, `triangles(kernel, params)` und `bounds(kernel)` gelten für beide
  Arten. Wer `solid` direkt liest, muss vorher `isFree()` fragen. In QML: `DocumentModel.isFreeForm(id)`.
- **STEP** lässt freie Körper aus. Die Export-Karte nennt sie vorher und bietet „Alle als 3MF exportieren…“ an.
- **Druckcheck:** Freie Körper werden mit `PrintLimits::weldMm` = 1e-6 geprüft; mit der üblichen Schweißweite sähen feine Dreiecke wie Lücken aus.
- **Schnittansicht:** `MeshKernel::section` liefert die Schnittfläche; die Darstellung selbst ist unverändert.
- **Geht nicht, mit Begründung in der Karte:** einzelne Flächen, Kanten und Ecken messen, Umriss (SVG/DXF), Last an einer Fläche.
- **Fenster-Tests:** `app_remix`, `app_export_step_free_form`, `app_free_body_views`; `samevolume:` in `--simulate`.

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 bestätigt:** `geo::MeshBody` als zweiter, undurchsichtiger Körpertyp (intern `manifold::Manifold`), Ergebnis eines Schritts ist `std::variant<Solid, MeshBody>`;
   gemischte Operationen tessellieren den präzisen Eingang mit Export-Qualität (0,01 mm). Netze haben „Bereiche“ (Dreiecksgruppen mit Herkunft), keine Flächennamen; Verweise auf
   Elemente freier Körper sind nicht erlaubt. ADR „Freie Körper im Feature-Graph“ wird in Teil a geschrieben (`docs/adr/`, nächste freie Nummer).
2. **Haltepunkt 2 bestätigt:** Reparatur = Manifold-Konstruktion (verschmilzt Doppelpunkte), Löcher bis 64 Randkanten werden triangulär geschlossen, Normalen vereinheitlicht;
   alles andere wird mit Bericht abgelehnt. Keine neue Bibliothek.
3. **Testdateien:** 20 Dateien, jede ≤ 1 MB, ohne Git LFS. Echte, frei lizenzierte Modelle (CC0/CC-BY, Quelle und Lizenz in `tests/fixtures/stl/README.md`);
   ≥ 5 kaputte Dateien entstehen **deterministisch aus sauberen** durch ein Skript im Repo (Löcher, gedrehte Normalen, doppelte Punkte, nicht-mannigfaltige Kante, zwei sich
   durchdringende Teile), damit keine fremden defekten Dateien weitergegeben werden. Zu große Dateien werden vereinfacht oder weggelassen.
4. Einheiten: STL ohne Einheit = mm. Hüllquader < 1 mm oder > 2 m → Hinweiskarte mit Ein-Klick-Umrechnung (×25,4, ×1000), nie still.
5. Dateiformat: Netz-Körper liegen als Asset (Inhaltsprüfsumme), `document.json` verweist nur darauf; neue Format-Version mit Migration und Roundtrip-Test.

## Haltepunkte (Teil a)
1. **ADR „Freie Körper im Feature-Graph“.** Empfohlener Entwurf: Die GAL bekommt einen zweiten Körpertyp `geo::MeshBody` (undurchsichtig wie `Solid`,
   intern `manifold::Manifold`). Ein Feature-Ergebnis ist `std::variant<Solid, MeshBody>`. Operationen, die beide mischen, wandeln den präzisen
   Eingang mit Export-Qualität (0,01 mm) in ein Netz und rechnen in Manifold; Ergebnis frei. Flächennamen gibt es bei Netzen nicht; stattdessen
   „Bereiche“ (Dreiecksgruppen mit Herkunft: aus welchem Eingangskörper/welcher Fläche) – das reicht für Farben und Auswahl, nicht für exakte
   Verweise. Verweise auf Elemente freier Körper sind **nicht** erlaubt (Werkzeuge ausgegraut).
2. **Import-Reparatur:** Empfehlung: Manifold-Konstruktion aus dem Netz (verschmilzt doppelte Punkte, prüft manifold); kleine Löcher schließen
   (eigene Funktion: Randschleifen ≤ N Kanten triangulieren); Normalen ausrichten; was danach nicht manifold ist → ablehnen mit Bericht („Das Netz hat
   37 Lücken, die zu groß zum Schließen sind“). Keine neue Bibliothek. Bestätigen.

## Teil 4.1a – Netz-Körper in der GAL
1. `geo::MeshBody` + Schnittstelle `MeshKernel` (Erzeugen aus Dreiecken, Transformieren, Boolean, Volumen/Fläche/Hülle, nach `TriangleMesh` für
   die Anzeige) in `src/geometry/gal`; Umsetzung `src/geometry/mesh/src/manifold_kernel.cpp`.
2. Golden: Würfel-Netz minus Kugel-Netz (Volumen ≈ Formel, Manifold-Toleranz), Transformation, manifold-Prüfung.

## Teil 4.1b – Feature-Graph
1. Ergebnis-Variante im Core (`FeatureOutput` → Variante), Neuberechnung, Cache, Szene (Anzeige wie bisher über `TriangleMesh`).
2. `combine` (AP-1.7) mit gemischten Eingängen: präzise Eingänge tessellieren (Export-Qualität), Manifold-Boolean, Ergebnis frei.
3. Feature-Typ `importMesh` (Datei in `assets/`, Lage-Werte nach ADR-0010, Wort `unit` mm|in|cm); Badge „frei geformt“ am Körper (Liste, Panel).
4. Ausgegraut mit Erklärung (UX §6): Abrunden, Abschrägen, Fläche ziehen, Aushöhlen-Verfahren 1, Bohrung (Hinweis: „Ein Loch geht über Formen ▸ Als
   Loch“). Text aus dem Meldungskatalog: „Abrunden braucht exakte Kanten. Dieser Körper ist frei geformt. Tipp: Runde die Kante vor dem Verschmelzen
   ab (Schritt ③).“ – Schritt-Nummer aus dem Rezept einsetzen.

## Teil 4.1c – Import mit Reparatur
1. Leser STL (binär/ASCII), 3MF (lib3mf, alle Objekte; Farben übernehmen), OBJ (einfacher eigener Leser: v/f, Gruppen = Körper) in `src/io`.
2. Reparatur nach Haltepunkt 2 im Hintergrund, Bericht als Karte („3 kleine Lücken geschlossen, 1200 Normalen gedreht“).
3. Einheit: STL ohne Einheit → mm; Hüllquader < 1 mm oder > 2 m → Hinweis „War das in Zoll/Metern?“ mit Ein-Klick-Umrechnung.
4. **Testkatalog** (Akzeptanzkriterium 1): 20 reale STL-Dateien (frei lizenziert, Quelle/Lizenz in `tests/fixtures/stl/README.md`, große Dateien mit Git LFS),
   davon ≥ 5 kaputt; erwartetes Ergebnis je Datei (importiert | repariert | abgelehnt mit Code) in `expected.json`.

## Teil 4.1d – Export und Remix-Ablauf
Export STL/3MF/OBJ freier Körper direkt; STEP: ohne freie Körper, mit Hinweis vorher und Ausweg 3MF (UX §6). UI-Test für den Remix-Fall: STL importieren, Zylinder „Als Loch“,
Ergebnis frei, Volumen plausibel, Undo (Akzeptanzkriterium 2).

## Abnahme
So probierst du es aus: Datei ▸ Importieren ▸ eine STL → Körper mit Badge „frei geformt“; Zylinder als Loch darauf → Loch; Kante anklicken → Abrunden
ausgegraut mit Erklärung.

## Nicht tun
Keine Umwandlung Netz → präzise Flächen. Keine Netz-Bearbeitung (Punkte ziehen).
