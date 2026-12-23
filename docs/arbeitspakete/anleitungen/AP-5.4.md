# AP-5.4 Startbildschirm „Was möchtest du bauen?“

**Größe:** M · **Phasendatei:** AP-5.4

## Ziel
Kacheln: Karte, Vase/Gefäß, Figur, Christbaumschmuck, Schild, Halterung, Box, Ersatzteil, Leer. Jede startet den passenden Baukasten oder bietet passende
Missionen und Bausteine an – keine starren Vorlagen. Eine Inspirations-Galerie mit ≥ 20 druckbaren Beispielen; „So gemacht“ öffnet den Baukasten mit genau
diesen Einstellungen. Dazu „Meine Kombinationen“ und zuletzt geöffnete Dateien mit großen Vorschaubildern. Von jeder Kachel in ≤ 2 Klicks am Ziel.

## Voraussetzungen
AP-5.3, AP-5.8 (Baukästen), AP-1.11d (Startseite Version 1, `StartPage.qml`), AP-5.1 (Missionen).

## Vorher lesen
`docs/02-ux-konzept.md` §11 (Startbildschirm), `docs/07-baukaesten.md`; Mockup (Startseite).

## Haltepunkte
1. **Kacheln ohne eigenen Baukasten** (Halterung, Ersatzteil, Box falls 5.13 noch nicht da): Empfehlung: Halterung → Mission 3 + Bausteine
   (Wandhalter-Lasche, Schraubenlöcher); Ersatzteil → kurzer Einstieg „Maße abnehmen“ (Hinweiskarte) + Skizze; Box → Generator Box (AP-4.8).

## Festlegungen (2026-12-23)
- **Kacheln sind Daten:** `resources/start/tiles.json`. Ein Ziel hat `type` (`kit`, `generator`, `mission`, `part`, `do`), `id`, Namen und eine
  Textzeile in beiden Sprachen; `instead` nennt, was gilt, solange der Baukasten fehlt. Eine Kachel ohne vorhandenes Ziel erscheint nicht,
  „kommt bald“ gibt es nicht. Karte, Vase und Figur warten auf die Baukästen `cards`, `vases` und `figures`.
- **Ein Ziel:** ein Klick. **Mehrere Ziele:** Die Kachel klappt an Ort und Stelle auf, der zweite Klick führt hin. Jedes Ziel beginnt in einem
  neuen Projekt (Missionen setzen fort, wo man war).
- **`do`-Ziele** stehen in `StartController::actions()` und haben ihren Weg in `Main.qml` (`startWith`).
- **Galerie:** `resources/inspiration/index.json` und je Beispiel ein Ordner mit `combination.json` (Baukasten) oder `model.fission` und `preview.png`.
  „So gemacht“ öffnet eine ungespeicherte Kopie, bei Baukästen mit genau diesen Optionen.
- **Zuletzt geöffnet** nennt auch verschwundene und beschädigte Dateien, statt sie wegzulassen.
- **Startzeit:** Unter den Kacheln entsteht alles erst nach dem ersten Bild; Bilder laden, wenn sie zu sehen sind; Dateien und Bilder der
  Kombinationen werden im Hintergrund gelesen und berechnet.

### Eine Kachel oder ein Beispiel ergänzen
1. Kachel: Eintrag in `tiles.json`, `scripts/tools/check_start.py` laufen lassen, in `tests/ui/e2e_start.py` unter `GOALS` eintragen, woran man das Ziel erkennt.
2. Beispiel: Eintrag in `index.json`, in `tests/unit/ui/test_start_page.cpp` („write the examples of the gallery“) bauen,
   `fission_unit_tests "[.generate-gallery]"` ausführen, neu bauen, `scripts/tools/make_gallery_pictures.py <Programm> <id>` für das Bild.

## Schritte
1. `StartPage.qml` erweitern (nach Mockup): Kachelreihe, Galerie, Zuletzt, Kombinationen.
2. Inspirations-Beispiele: `resources/inspiration/<id>/` mit `.fission` (oder Baukasten-Zustand + Seed) und Vorschaubild; ≥ 20; Test: jedes lädt, ist gültig,
   Druckcheck ohne rote Funde (Akzeptanzkriterium 2).
3. „So gemacht“: öffnet ein neues Dokument mit dem Baukasten im gespeicherten Zustand.
4. Klickpfade messen (Test: je Kachel Ziel in ≤ 2 Aktionen – Fenster-Test mit `click:`-Folgen oder Prüfung der Konfiguration).

## Abnahme
So probierst du es aus: Programm starten → „Karte“ → Baukasten Karten; Galerie ▸ „So gemacht“ → Baukasten mit diesen Einstellungen.

## Nicht tun
Keine festen Vorlagen-Dateien, die nur beschriftet werden.
