# AP-3.9 glTF und USDZ

**Größe:** M · **Phasendatei:** AP-3.9

## Ziel
Ein Körper aus Fission359 landet mit Farben in einem Spiele-Programm, auf einer Webseite oder als AR-Objekt im Zimmer.

## Voraussetzungen
AP-3.8 (Exportkarte, Netz des Exports), AP-3.4 (Farben je Körper und Fläche).

## Vorher lesen
`docs/06-rueckfragen.md` R20; `docs/08-gestaltung.md` §7; `docs/03-architektur.md` §6; `docs/adr/0000-vorlage.md`.

## Ausgangslage im Code
- `ExportController::start` vernetzt im Hintergrund und verteilt nach Format; `io::exportObj` schreibt bereits Farben je Körper und Fläche.
- `ExportCard.qml` hat die Zwecke 3D-Druck, Andere Programme und Bild und sagt, dass die übrigen später kommen.
- Materialien der Filamente: `core::FilamentMaterial`.

## Festlegungen (entschieden 2026-12-23)
1. Eigener Schreiber, keine neue Bibliothek: [ADR-0019](../../adr/0019-gltf-und-usdz.md) (Begründung, Einheiten, Achsen, Grenzen).
2. **GLB:** Meter, Y oben, umgerechnet in den Punkten statt als Skalierung am Knoten; Vorderseite nach +Z. Ein Knoten und ein Netz je Körper
   mit Namen, je Farbe ein Primitive mit Material (linear, metallic 0, Rauheit nach Filament). Normalen: rund weich, Kanten scharf. Nullpunkt:
   Mitte unten der exportierten Körper.
3. **USDZ:** ZIP ohne Kompression, 64-Byte-Ausrichtung, eine USDA-Datei, `metersPerUnit = 0.001`, `upAxis = "Y"`, UsdPreviewSurface je Farbe,
   Unterkante auf 0. Namen als gültige Bezeichner, der echte Name als `displayName`.
4. Gleiches Dokument, gleiche Bytes; Zahlen unabhängig von der Sprache, fester Zeitstempel.
5. **Exportkarte:** Zwecke „Spiele-Programme“ (GLB) und „Web und AR“ (GLB oder USDZ, mit einem Satz, wofür). Feinheit wie beim Netz-Export
   (Vorgabe „Normal“), geschätzte Größe. Löcher und ausgeblendete Körper wie bei STL. Im Hintergrund, abbrechbar, atomisch; im Browser als
   Download.
6. Kein neues Feld im Dateiformat, keine Texturen, kein FBX, kein Import.

## Schritte
1. ADR, bei einer Bibliothek Eintrag in `THIRD_PARTY_NOTICES.md`.
2. `io::exportGlb`: ein Knoten je Körper mit Namen, ein Material je Farbe.
3. `io::exportUsdz`.
4. Exportkarte: Zwecke „Spiele-Programme“ und „Web und AR“, Hinweis „kommt später“ entfernen, Suchwörter, Texte Deutsch und Englisch.

## Tests
Datei zurücklesen: Dreiecksanzahl, Größe in Metern, Farben, Namen; feste Testdateien gegen den glTF-Validator.

## Nicht tun
Kein FBX. Keine Texturen und Animationen.

## Abschlussvermerk (2026-12-23)
- Gebaut: `io::exportGlb`, `io::exportUsdz` (`scene_export.h`, gemeinsames Netz in `scene_mesh.cpp`), beide Zwecke auf der Exportkarte.
- „Auf dem Druckbett anordnen“ und der Umriss für den Laser fehlen bei diesen Zwecken: Sie gehören zum Drucken und Schneiden.
- **Offen:** offizieller glTF-Validator (seine zutreffenden Regeln sind als Tests nachgebaut), Öffnen auf einem iPhone, Probe in einem
  Spiele-Programm.
