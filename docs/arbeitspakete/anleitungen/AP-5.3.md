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
| **d** | Eigene Bausteine: aus einer Auswahl speichern, Benutzerordner, als Datei teilen und öffnen | gebaut |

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

8. **Eigener Baustein:** genau die Schritte, aus denen **ein** Körper entsteht, samt Dateien und Maßen. Hängt einer an etwas außerhalb
   (Hilfsebene, anderer Körper, fremde Skizzenkante), wird abgelehnt und der Schritt genannt; es gibt keine halben Bausteine.
9. **Freigegebene Maße:** höchstens 8. Bereich aus dem Schieber, sonst halber bis doppelter Wert. Jedes Ende wird beim Speichern
   gerechnet und bei Bedarf nach innen geholt; die Karte nennt danach, was kleiner wurde oder fest bleibt.
10. **Nur gleich ist gut genug:** Der fertige Baustein muss Volumen und Größe des Originals haben, sonst wird er nicht gespeichert.
11. **Andockpunkt:** Mitte der gewählten ebenen Fläche, sonst der Unterseite. Der Schritt am Ende, der sie auf den Ursprung legt, folgt den
    freigegebenen Maßen. Angeboten werden Fläche und Kante, keine Spitzen. Freie Körper bleiben „einzeln“.
12. **Ohne Lizenz und Autor**, solange die Person nichts einträgt. Die Kennung ist zufällig.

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

## Bausteine aus Teil e
| Baustein | Maße (Bereich in mm) | Verwendung |
|---|---|---|
| Schnapphaken | Breite 4–40, Länge 10–40, Dicke 1–2,5, Einhaken 0,6–3 | vereinen; zwei Arme, von beiden Seiten gleich |
| Schnapp-Raste | wie der Haken, Spiel 0,05–0,4 (Druckerprofil) | ausschneiden; Tiefe = Länge + 3 × Einhaken + Spiel |
| Griffmulde | Breite 20–200, Öffnung 20–60, Tiefe 6–18 | ausschneiden; hinter dem unteren Rand vertieft, Schrägen 45° |
| Eckwinkel | Breite 30–120, Schenkel 25–100, Dicke 2–6, Loch 2,5–6 | einzeln; Steg und vier Löcher |
| Logo-Platte | 30–250 × 20–250, Dicke 1–12, Eckenradius 0–10, Löcher 0 oder 2 | vereinen |

- **Dehnung des Schnapphakens:** Dehnung = 1,5 × Dicke × Biegung ÷ Länge² (Bayer, Snap-Fit Joints for Plastics). Bei höchstens 2 % für PLA hakt
  er um höchstens Länge² ÷ (75 × Dicke) ein. Das eigene Maß „Einhaken_echt“ rechnet das aus; greift die Grenze, steht der Grund sichtbar
  darunter. Das gilt für jedes Maß der Form `min(Wunsch, …)` mit Kommentar.
- **Ein ausgerechnetes Maß hat keinen Schieber:** Ziehen würde die Formel löschen.
- **Druckrichtung:** Das Profil des Hakens ist längs X überall gleich, er druckt liegend ohne Stützen. Der Hinweis steht in der Beschreibung.
- **Offen:** Der Eckwinkel dockt an eine Fläche. An einer Innenkante sitzt er erst, wenn das Andocken innere von äußeren Kanten unterscheidet.
- **Offen:** Haken und Raste haben eigene Maße; gleich bleiben sie nur, wenn man in die Raste die Namen der Hakenmaße einträgt.

- **Reihenfolge der Kacheln:** nach Häufigkeit (`rankOf` in `part_controller.cpp`), Öse, Schraubenlöcher und Füße zuerst. Ein neuer
  Baustein wird dort eingetragen, sonst steht er am Ende.
- **Suchwörter:** Ein Baustein nimmt keinem Werkzeug oder Baukasten den ersten Platz der Befehlssuche; bei Gleichstand steht er dahinter
  (geprüft in `test_command_search.cpp` für die Bausteine aus Teil e).

Kategorien in der Bibliothek lohnen sich, sobald die Kacheln nicht mehr auf einen Blick zu sehen sind; bis dahin genügt die Suche.

## So ist es gebaut (d)
- **Kern:** `core/part_from_body.h`: `partOutlook` (schnell: was geht mit, was steht im Weg, welche Maße) und `makePart` (langsam, abbrechbar,
  im Hintergrund).
- **Ordner:** `services/part_store.h`, eine Datei je Baustein in `parts` der Programmdaten. Was da liegt, wird nie überschrieben, auch
  Unlesbares nicht; Löschen gibt den Inhalt zurück, damit „Rückgängig“ geht.
- **Oberfläche:** `ui/own_parts_controller.h` (in QML `MyParts`), `OwnPartCard.qml` (die gewählte Seite bleibt
  in der Ansicht markiert), Abschnitt „Meine Bausteine“ in `LeftPanel.qml`.
- **Fremde Dateien:** Grenzen in `io/part_file.h`, geprüft vor dem Auspacken. Gleicher Inhalt wird nicht doppelt aufgenommen; dieselbe
  Kennung mit anderem Inhalt bekommt eine neue Kennung und einen Namenszusatz.

## Tests
Öse an Sternspitze, Stern ändern (Radius) → Öse folgt (Lage gemessen); Scharnier Print-in-Place: Spalt ≥ Spiel aus Profil; jeder mitgelieferte Baustein
lädt und ist gültig; eigener Baustein Roundtrip.

## Abnahme
Ablauf C Schritt 3 als UI-Test. So probierst du es aus: Stern, Bibliothek ▸ Aufhänger-Öse an eine Spitze ziehen → rastet ein; Zacken-Radius ändern → Öse wandert mit.

## Nicht tun
Keine Online-Bibliothek (Backlog B-9). Keine Bausteine mit fremden Lizenzen.
