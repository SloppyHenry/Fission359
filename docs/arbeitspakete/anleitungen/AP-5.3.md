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
| **c** | Weitere Bausteine: Scharnier (Print-in-Place), Schnappverschluss, Kabelclip, Wandhalter-Lasche, Magnettasche, Griffmulde, Box-Ecken, Gewindeeinsatz, Logo-Platte | offen |
| **d** | Eigene Bausteine: aus einer Auswahl speichern, Benutzerordner, als Datei teilen und öffnen | offen |

## Festlegungen (ADR-0017)
1. Ein Baustein wird beim Einfügen zu einer **Rezept-Gruppe gewöhnlicher Schritte** plus einem Schritt `dock`. Nichts ist eingekapselt.
2. `Document::groups`: Id, Name, Schritt-Ids, Herkunft. Eine Gruppe ändert nie das Ergebnis. **Dateiformat 12**.
3. `dock` = Verweis auf Fläche, Kante oder Spitze, dazu Versatz und Drehung als eintippbare Werte. Der Zielkörper bleibt ein eigener Körper;
   vereinen oder ausschneiden ist ein normaler Kombinieren-Schritt der Gruppe.
4. Spitzen über Namen aus der Form (`tip[i]`). Gibt es Spitze i nicht mehr: „braucht Hilfe“ mit „An die nächste Spitze setzen“, nie von selbst.
5. Freie Körper sind kein Ziel; die Hinweiszeile erklärt es, der Baustein steht dann für sich.

## So ist es gebaut (a und b)
- **Kern:** `core/docking.h` (Spitzen finden, Lage am Ziel), `core/part.h` (`Part`, `insertPart`), Schritt in `features/src/dock.cpp`,
  Datei in `io/part_file.h`. Eine Form bietet Spitzen an, indem ihr `FeatureType` `tips()` liefert.
- **Oberfläche:** `ui/part_controller.h` (Ziehen, Einrasten: Spitze bis 28 px, Kante bis 10 px, sonst Fläche, sonst Druckbett),
  `document_model_parts.cpp`, `PartTile.qml`, `PartDragLayer.qml`, `GroupRow.qml`.
- **Neuer Baustein (Teil c):** in `tests/unit/ui/test_make_parts.cpp` beschreiben (Andockpunkt = Ursprung, +Z weg vom Ziel, +X längs), den
  versteckten Test „write the parts of the library“ laufen lassen, Datei nach `resources/parts/` übernehmen, Golden in
  `tests/unit/io/test_library_parts.cpp` ergänzen (alle Ecken des Bereichs der Maße gültig).

## Schritte Teil c
1. Je Baustein Maße, Grenzen und Andockpunkte festlegen; Spiel aus dem Druckerprofil bzw. AP-3.7, nicht als feste Zahl.
2. Beschreiben, erzeugen, Golden-Test. Scharnier: Spalt ≥ Spiel aus dem Profil.
3. Ab etwa acht Bausteinen Kategorien in der Bibliothek.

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
