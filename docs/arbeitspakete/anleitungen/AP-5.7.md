# AP-5.7 Versionsverlauf („Zeitreise“) und Varianten

**Größe:** M · **Phasendatei:** AP-5.7

## Ziel
Beim Speichern entstehen automatisch Versionen (Größe begrenzt), mit Vorschaubildern; „Diese Version wiederherstellen“ oder „Als Kopie öffnen“.
**Varianten**: eine Datei, mehrere Maß-Sätze („Klein“, „Groß“), umschaltbar. Eine Version von vor 10 Speichervorgängen lässt sich wiederherstellen.

## Teilpakete
| Teil | Inhalt | Stand |
|---|---|---|
| a | Versionsverlauf (Schritte 1 und 2) | gebaut, Festlegungen unten |
| b | Varianten (Schritt 3), Vorschaubild nur 3D-Ansicht | gebaut, Festlegungen unten |

## Voraussetzungen
AP-1.10 (Dateiformat), AP-2.9 (benannte Maße – Varianten sind Maß-Sätze).

## Vorher lesen
`docs/03-architektur.md` §3.5 (Undo-Stapel nicht in der Datei; Versionsverlauf übernimmt das), §7; AP-1.10-Anleitung.

## Festlegungen (Teil a)
- Ablage in der Datei: `versions/<n>/` mit `document.json`, `preview.png` (höchstens 320 px) und `info.json` (Zeit, Programmversion, Anzahl Schritte und Körper,
  Prüfsummen, benötigte Dateien). Dateien, die nur noch Versionen brauchen, liegen einmal je Inhalt unter `versions/assets/<sha256>`, nicht in `assets/`: So
  sieht das Projekt sie nicht, und eine beschädigte Datei einer Version macht das Projekt nicht „beschädigt“.
- Eine Version ist der Stand, der überschrieben wird. Sie entsteht nur, wenn sich der Inhalt unterscheidet (verglichen im aktuellen Format), nie bei Autosave.
- Höchstens 50 Versionen oder 20 MB (unkomprimiert gerechnet), älteste zuerst weg. Nummern bleiben stabil.
- „Speichern unter“ beginnt ohne Verlauf; der Verlauf bleibt in der alten Datei. Eine ersetzte fremde Datei wird keine Version.
- Einstellung „Versionen in der Datei behalten“ aus: Das nächste Speichern entfernt den Verlauf. „Alle Versionen entfernen“ fragt in der Karte nach.
- Wiederherstellen ist ein Undo-Schritt (`restoreVersion`) samt Farbpalette; „Als Kopie öffnen“ ergibt ein ungespeichertes Projekt in eigenem Tab.
- `document.json`, Manifest und `formatVersion` bleiben unverändert. Ältere Programme übergehen `versions/`, schreiben den Ordner beim Speichern aber nicht mit.
  Ist ein Eintrag einer Version als ZIP-Eintrag defekt, lehnt ein älteres Programm die ganze Datei ab; das aktuelle öffnet sie.

## Festlegungen (Teil b)
- Eine Variante ist ein Name und je benanntem Maß eine Formel. Name, Art, Kommentar und Regler eines Maßes gelten in allen Varianten.
- Es gibt nur eine Wahrheit: Die Formeln der **aktiven** Variante sind die der Maße selbst (`parameters`); nur die anderen Varianten tragen eigene.
- Die erste neue Variante macht auch den bisherigen Stand zu einer Variante, damit nichts verloren geht. Die neue startet mit den jetzigen Werten und ist aktiv.
- Maß anlegen: in allen Varianten mit demselben Wert. Umbenennen: auch in den Formeln der nicht aktiven Varianten. Löschen: in allen; benutzt es
  nur eine andere Variante, fragt die Karte trotzdem nach. Undo bringt den Wert jeder Variante zurück.
- Alle Varianten werden bei jeder Änderung durchgerechnet. Ein Fehler in einer nicht aktiven steht sofort in der Tabelle (Warnzeichen und Satz).
- Aktive Variante löschen: Die nächste (sonst die davor) wird aktiv. Die letzte lässt ihre Werte stehen. Alles ist je ein Undo-Schritt.
- Datei: Format 10, Aufbau in [Architektur §7](../../03-architektur.md#7-dateiformat-fission). Passen Varianten und Maße nicht zusammen, gilt die Datei als beschädigt.
- Vorschaubild: nur die 3D-Ansicht ohne Werkzeuge darüber, höchstens 320 px.

## Haltepunkte
1. **Wo liegen Versionen?** Empfehlung: **in der Datei** unter `versions/<n>/document.json` + `preview.png` (nur `document.json` ist klein; keine Caches),
   höchstens 50 Versionen oder 20 MB, älteste zuerst weg; „Versionen in der Datei behalten“ abschaltbar (für das Teilen ohne Verlauf).
   Alternative: Ordner neben der Datei (unordentlich).

## Schritte
1. Speichern (AP-1.10) legt vor dem Überschreiben die bisherige `document.json` als Version ab (mit Zeit, App-Version, Vorschaubild). Migration:
   alte Versionen werden beim Wiederherstellen migriert (gleiche Migrationskette).
2. Oberfläche: Datei ▸ Versionen… – Liste mit Bild, Zeit, kurzer Zusammenfassung (Anzahl Schritte/Körper); „Wiederherstellen“ (ersetzt das Dokument –
   ein Undo-Schritt? Empfehlung: ja, als „Version von 14:32 wiederhergestellt“, damit man zurück kann) und „Als Kopie öffnen“ (neuer Tab, AP-1.11).
3. Varianten: Dokument bekommt `variants` (Name → Map Maßname → Ausdruck) und `activeVariant`; Umschalter in der Maße-Tabelle (AP-2.9); Umschalten ist
   ein Undo-Schritt. Datei: neue Felder → Roundtrip + Migration.

## Tests
12-mal speichern mit Änderungen → Version 2 wiederherstellen = Inhalt von damals (`sameContentAs`); Grenze 50/20 MB greift; Varianten-Umschalten
ändert Maße und Geometrie, Undo.

## Abnahme
So probierst du es aus: Datei mehrmals speichern, Datei ▸ Versionen → alte Version „Als Kopie öffnen“. Maße ▸ Variante „Groß“ anlegen, umschalten.

## Nicht tun
Kein Zusammenführen von Versionen (kein Git im Programm).
