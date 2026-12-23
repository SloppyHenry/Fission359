# ADR-0019: glTF und USDZ mit eigenem Schreiber

- **Status:** angenommen
- **Datum:** 2026-12-23
- **Arbeitspaket:** AP-3.9

## Kontext
Körper sollen mit Farben in Spiele-Programme, auf Webseiten und als AR-Objekt ins Zimmer (R20). Die üblichen Formate dafür sind GLB
(glTF 2.0 binär) und USDZ. Die Browser-Version (ADR-0014) muss sie ebenso schreiben können.

## Optionen
1. **Bibliotheken** (tinygltf oder cgltf; OpenUSD). · Geprüfter Code. · glTF-Bibliotheken nehmen uns wenig ab, OpenUSD ist sehr groß und
   im Browser kaum zu bauen; zwei neue Abhängigkeiten.
2. **Eigener Schreiber.** · Wir brauchen nur Netze, Namen und einfarbige Materialien; JSON gibt es schon. · Die Regeln der Formate müssen
   wir selbst einhalten und prüfen.
3. **FBX-SDK.** · Unfreie Lizenz, mit der GPL nicht vereinbar.

## Entscheidung
**Option 2**, in `src/io`.
- **Achsen:** Beide Formate haben Y oben. Aus (x, y, z) wird (x, z, −y); die Vorderseite (Blick „Vorne“) zeigt nach +Z.
- **Einheiten:** GLB in Metern, fertig in den Punkten und ohne Skalierung am Knoten. USDZ in Millimetern mit `metersPerUnit = 0.001`.
- **Nullpunkt:** Mitte unten aller exportierten Körper zusammen. So stehen sie auf dem Boden, und Float32 reicht weit weg vom Ursprung.
- **Aufbau:** ein Knoten je Körper mit Namen, je Farbe ein Teilnetz, je Farbe ein Material für die ganze Datei. Farben linear statt sRGB,
  metallic 0, Rauheit nach dem Filament-Material.
- **Normalen** entstehen aus dem Export-Netz: innerhalb einer Fläche weich bis 40°, über Flächengrenzen hinweg nur bis 12° (tangentiale
  Rundungen). Freie Körper zählen als eine Fläche.
- **USDZ** ist ein ZIP ohne Kompression, Inhalt auf 64 Byte ausgerichtet, mit einer lesbaren USDA-Datei. Bezeichner nur aus Buchstaben,
  Ziffern und `_`, eindeutig; der echte Name steht als `displayName`.
- **Gleiche Körper, gleiche Bytes:** fester Zeitstempel, Zahlen mit `std::to_chars`, Normalen und Farben gerundet.

## Konsequenzen
- Keine neue Abhängigkeit, derselbe Weg auf allen Plattformen.
- USDA ist Text: Die Datei ist etwa dreimal so groß wie dieselbe GLB.
- Grenzen: keine Texturen, keine Animationen, kein Import, kein FBX, höchstens 4 GB. „Klar“ wird undurchsichtig geschrieben.
- **Revisionskriterium:** Werden Texturen, Animationen oder das binäre USDC nötig, Option 1 neu bewerten.

## Belege
`tests/unit/io/test_scene_export.cpp` liest beide Dateien zurück und prüft die zutreffenden Regeln des glTF-Validators. Der Validator selbst
und ein iPhone standen nicht zur Verfügung.
