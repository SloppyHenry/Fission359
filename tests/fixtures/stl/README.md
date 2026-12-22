# STL-Testkatalog (AP-4.1c)

20 STL-Dateien für den Import: 12 saubere und 8 absichtlich kaputte. Alle Formen berechnet
`scripts/tools/make_stl_fixtures.py`; es ist nichts Fremdes darin (Lizenz wie das Projekt, GPL-3.0-or-later).
Nach einer Änderung am Skript neu erzeugen:

```bash
python3 scripts/tools/make_stl_fixtures.py
```

`expected.json` nennt je Datei das Ergebnis:

- `result`: `imported` (unverändert), `repaired` (repariert) oder `refused` (abgelehnt)
- `bodies`, `volume` (mm³, im Skript aus der sauberen Form berechnet)
- `repairs`: genau diese Reparaturen, alles andere ist 0
- `code`, `count`: Grund der Ablehnung und Anzahl der Stellen (`MeshImportError`)

Geprüft von `tests/unit/io/test_stl_catalogue.cpp`.
