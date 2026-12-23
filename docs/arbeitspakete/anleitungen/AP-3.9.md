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

## Haltepunkte
1. **ADR:** eigener Schreiber (GLB und USDA im ZIP ohne Kompression sind überschaubar) oder Bibliothek (Lizenz GPL-3-kompatibel, Browser-Version
   muss bauen). FBX nicht (proprietäres SDK).
2. **Einheiten und Achsen:** glTF rechnet in Metern mit Y nach oben, USDZ gibt beides in der Datei an. Umrechnung im ADR festhalten.

## Schritte
1. ADR, bei einer Bibliothek Eintrag in `THIRD_PARTY_NOTICES.md`.
2. `io::exportGlb`: ein Knoten je Körper mit Namen, ein Material je Farbe.
3. `io::exportUsdz`.
4. Exportkarte: Zwecke „Spiele-Programme“ und „Web und AR“, Hinweis „kommt später“ entfernen, Suchwörter, Texte Deutsch und Englisch.

## Tests
Datei zurücklesen: Dreiecksanzahl, Größe in Metern, Farben, Namen; feste Testdateien gegen den glTF-Validator.

## Nicht tun
Kein FBX. Keine Texturen und Animationen.
