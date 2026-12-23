# AP-5.3 Bausteine-Bibliothek

**Größe:** L · **Phasendatei:** AP-5.3

## Ziel
Bausteine sind intelligente Fertigteile: ein gespeichertes Teil-Rezept mit freigegebenen Maßen und **Andockpunkten** („auf Fläche, Mitte“, „an Kante“,
„an Spitze“). Mitgeliefert: Aufhänger-Öse, Schraubenloch-Gruppe, Scharnier (Print-in-Place), Schnappverschluss, Kabelclip, Wandhalter-Lasche,
Magnettasche, Füße, Griffmulde, Box-Ecken, Gewindeeinsatz, Logo-Platte. Eigene Bausteine aus einer Auswahl erstellen und als `.fissionpart` teilen.
Bibliotheks-Leiste mit Suche und Vorschaubildern; Ziehen mit Andocken. Die Aufhänger-Öse rastet an einer Sternspitze ein und folgt ihr, wenn sich der
Stern ändert (Ablauf C Schritt 3).

## Voraussetzungen
AP-2.9 (Maße), AP-2.10 (Verweise: Andocken ist ein Verweis), AP-1.10 (Dateiformat), AP-4.8 (Stern als Generator).

## Vorher lesen
`docs/07-baukaesten.md` (Abgrenzung Baustein/Generator/Baukasten), `docs/02-ux-konzept.md` §3 (Bibliothek), §15 C; AP-2.10-Anleitung.

## Teilpakete
| Teil | Inhalt | Stand |
|---|---|---|
| **a** | Gruppen im Dokument, Schritt `dock`, Spitzen, Format `.fissionpart`, Einfügen | gebaut |
| **b** | Aufhänger-Öse, Schraubenlöcher, Füße; Bibliothek mit Suche, Ziehen und Einrasten; Gruppen im Rezept | gebaut |
| **c** | Scharnier (Print-in-Place), Magnettasche, Kabelclip, Wandhaken, Schraubdom für Einschmelzgewinde; Griffe für `dock` | gebaut |
| **d** | Eigene Bausteine: aus einer Auswahl speichern, Benutzerordner, als Datei teilen und öffnen | offen |

## Festlegungen (ADR-0017)
1. Ein Baustein wird beim Einfügen zu einer **Rezept-Gruppe gewöhnlicher Schritte** plus einem Schritt `dock`. Nichts ist eingekapselt.
2. `Document::groups`: Id, Name, Schritt-Ids, Herkunft. Eine Gruppe ändert nie das Ergebnis. **Dateiformat 12**.
3. `dock` = Verweis auf Fläche, Kante oder Spitze, dazu Versatz und Drehung als eintippbare Werte. Der Zielkörper bleibt ein eigener Körper;
   vereinen oder ausschneiden ist ein normaler Kombinieren-Schritt der Gruppe.
4. Spitzen über Namen aus der Form (`tip[i]`). Gibt es Spitze i nicht mehr: „braucht Hilfe“ mit „An die nächste Spitze setzen“, nie von selbst.
5. Freie Körper sind kein Ziel; die Hinweiszeile erklärt es, der Baustein steht dann für sich.

6. **Spiel aus dem Druckerprofil:** Ein Maß mit `fit: "clearance"` bekommt beim Einfügen das Spiel des Projekts (`PartPlace::clearance`),
   auf seinen Schieber-Schritt gerundet und nie darunter, solange sein Bereich das zulässt. Danach ist es ein gewöhnliches Maß.
7. **Griffe von `dock`:** zwei Pfeile (`along`, `across`) außerhalb des Bausteins und ein Ring (`turn`). `away` bleibt ein Zahlenfeld,
   denn ein abgehobener Baustein hält nicht.

## So ist es gebaut (a bis c)
- **Kern:** `core/docking.h` (Spitzen finden, Lage am Ziel), `core/part.h` (`Part`, `insertPart`), Schritt in `features/src/dock.cpp`,
  Datei in `io/part_file.h`. Eine Form bietet Spitzen an, indem ihr `FeatureType` `tips()` liefert.
- **Oberfläche:** `ui/part_controller.h` (Ziehen, Einrasten: Spitze bis 28 px, Kante bis 10 px, sonst Fläche, sonst Druckbett),
  `document_model_parts.cpp`, `PartTile.qml`, `PartDragLayer.qml`, `GroupRow.qml`.
- **Neuer Baustein:** in `tests/unit/ui/test_make_parts.cpp` beschreiben (Andockpunkt = Ursprung, +Z weg vom Ziel, +X längs), den
  versteckten Test „write the parts of the library“ laufen lassen, Datei nach `resources/parts/` übernehmen, Golden in
  `tests/unit/io/test_library_parts.cpp` ergänzen (alle Ecken des Bereichs der Maße gültig).

## Bausteine aus Teil c
| Baustein | Maße (Bereich in mm) | Verwendung |
|---|---|---|
| Scharnier | Breite 24–150, Flügellänge 12–80, Flügeldicke 2,5–6, Spalt 0,2–0,6 (Spiel + bis 0,1) | vereinen; zwei Teile auf einer Achse, Kegel unter 45° |
| Magnettasche | Durchmesser 2–40, Höhe 0,5–20, Spiel 0,05–0,5 (Druckerprofil) | ausschneiden |
| Kabelclip | Kabel 2–40, Wand 1,2–6, Breite 3–60 | vereinen; Öffnung = 0,7 × Kabel |
| Wandhaken | Breite 4–60, Tiefe 5–100, Dicke 2–15, Nase 1–40 | vereinen; Stütze unter dem Arm |
| Schraubdom | Loch 2–12, Wand 1,2–8, Höhe 3–80 | vereinen; Loch endet 1 mm über dem Fuß, Einführschräge 0,5 mm |

**Noch nicht gebaut** (nach Bedarf, gleicher Weg): Schnappverschluss, Griffmulde, Box-Ecken, Logo-Platte. Kategorien in der Bibliothek
lohnen sich, sobald die Kacheln nicht mehr auf einen Blick zu sehen sind; bis dahin genügt die Suche.

## Schritte Teil d
1. Auswahl (Körper oder Schritte) ▸ „Als Baustein speichern“: Maße freigeben (Liste mit Häkchen), Andockpunkt wählen (Fläche oder Kante),
   Name. Schritte, die auf Körper außerhalb der Auswahl verweisen, mit Erklärung ablehnen.
2. Speichern in den Benutzerordner (hinter `src/services/`), Anzeige neben den mitgelieferten.
3. `.fissionpart` hineinziehen oder öffnen: Meldungen aus dem Katalog gibt es schon (`notAPart`). Roundtrip-Test.

## Tests
Öse an Sternspitze, Stern ändern (Radius) → Öse folgt (Lage gemessen); Scharnier Print-in-Place: Spalt ≥ Spiel aus Profil; jeder mitgelieferte Baustein
lädt und ist gültig; eigener Baustein Roundtrip.

## Abnahme
Ablauf C Schritt 3 als UI-Test. So probierst du es aus: Stern, Bibliothek ▸ Aufhänger-Öse an eine Spitze ziehen → rastet ein; Zacken-Radius ändern → Öse wandert mit.

## Nicht tun
Keine Online-Bibliothek (Backlog B-9). Keine Bausteine mit fremden Lizenzen.
