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
