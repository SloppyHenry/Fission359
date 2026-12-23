# AP-3.6 Druckausrichtung vorschlagen

**Größe:** M · **Phasendatei:** AP-3.6

## Ziel
Das Programm schlägt gute Lagen für den Druck vor: große ebene Flächen nach unten, wenig Überhang, gute Haftung, geringe Höhe und – mit kurzer
Erklärung – **Festigkeit** (Last nicht quer zu den Schichten). Vorschläge als Kärtchen mit Mini-Vorschau; Übernehmen ändert die Drehung im Rezept.
Bei der Wandhalterung (Ablauf B) wird die festigkeitsgünstige Lage vorgeschlagen und begründet.

## Voraussetzungen
AP-3.2 (Überhang-Analyse), AP-1.6 (Drehung im Rezept, ADR-0010).

## Vorher lesen
`docs/02-ux-konzept.md` §15 B Schritt 6 („Für mehr Festigkeit auf die Seite legen.“); AP-3.2-Anleitung; ADR-0010 (Drehung = drei Winkel am Schritt).

## Zerlegung (2026-12-03)
| Teil | Inhalt | Stand |
|---|---|---|
| **3.6a** | Rechenkern `suggestOrientations` in `src/analysis/orientation.*` (ohne Qt, abbrechbar), Golden-Tests | gebaut (PR AP-3.6a) |
| **3.6b** | Hintergrundlauf (`OrientationController`), Karte „Druckausrichtung“ mit Gründen und „So hinlegen“ (ein Undo-Schritt: rotX/rotY/rotZ und z), Last an gewählter Fläche | gebaut (PR AP-3.6b) |
| **3.6c** | Mini-Vorschau je Vorschlag, Lösung „Beste Lage suchen“ am Überhang-Fund im Druckcheck (AP-3.2d), Lastpfeil in der Ansicht | gebaut |

## Festlegungen (2026-12-03)
1. **Festigkeit (Haltepunkt 1):** Nur mit angegebener Lastrichtung `L`. Strafe = |L · hoch|: 0 = Last liegt in den Schichten (stark), 1 = quer
   zu den Schichten (schwach). Ohne Last zählt die Festigkeit nicht. Die Annahme „Last senkrecht zur Bohrungsfläche“ bei Halterungen setzt die Oberfläche (3.6b), der Kern bekommt nur `L`.
2. **Mehrere Körper (Haltepunkt 2):** je Körper ein Lauf (Vorschlag je gewähltem Körper), wie beim Druckcheck.
3. **Kandidaten:** die gegenwärtige Lage, die 5 übrigen Hauptrichtungen und die 10 größten ebenen Flächen (Fläche ≥ 4 mm² und ≥ 0,5 % der Oberfläche; Normalen
   innerhalb 0,3°, Ebene innerhalb 0,05 mm zusammengefasst); gleiche Richtungen (< 1°) nur einmal.
4. **Bewertung** (höher ist besser): `−3·Überhanganteil + 1,5·Auflage/größte Auflage − 0,5·(Höhe−min)/(max−min) − 2,5·|L·hoch|`. Überhang = nach unten
   gerichtete Fläche über der Grenze (Profil, 45°), die nicht flach auf dem Bett liegt; Brücken zählen als Überhang (brauchen Stützen). Gewichte sind Konstanten in
   `orientation.cpp`: Überhang entscheidet, ob der Druck gelingt, dann Last, Auflage, Höhe.
5. **Gründe** gegen die gegenwärtige Lage: `lessOverhang` (Anteil um ≥ 2 Punkte kleiner), `stronger` (|L·hoch| um ≥ 0,2 kleiner), `bigBase` (≥ 1,5-fache
   Auflage), `lower` (≤ 0,8-fache Höhe). Die Oberfläche zeigt die Top 3 ohne die gegenwärtige Lage und nur, wenn sie besser ist als diese.
6. Ergebnis je Kandidat: `down` (Richtung, die nach unten zeigt), 3×3-Drehung, `lift` (mm, danach liegt der tiefste Punkt auf dem Bett). Die Euler-Winkel
   für das Rezept (ADR-0010) rechnet 3.6b.
1. **Festigkeit:** Empfehlung einfache, erklärbare Heuristik: Der Nutzer gibt optional die **Lastrichtung** an (Pfeil an einer Fläche: „hier hängt
   etwas dran“); ohne Angabe nimmt das Programm bei Halterungen (Körper mit Bohrungen in einer Fläche) an, dass die Last senkrecht zur
   Bohrungsfläche wirkt. Bewertung: Schichten sollen nicht senkrecht zur Biegespannung liegen → Lage, in der die Biegekante parallel zu den
   Schichten liegt, wird bevorzugt. Erklärungstext je Vorschlag. Bestätigen.
2. **Kombinierte Körper/mehrere Körper:** Empfehlung: Vorschlag je gewähltem Körper.

## Schritte
1. Kandidaten (rein, `src/analysis/orientation.*`): je große ebene Fläche (Top 10 nach Größe) „diese Fläche nach unten“, dazu die 6 Hauptlagen;
   Duplikate entfernen.
2. Bewertung je Kandidat: Überhangfläche (aus AP-3.2, auf gedrehtem Netz), Kontaktfläche zum Bett, Höhe, Festigkeit (Haltepunkt 1); gewichtete
   Summe mit festen Gewichten (Konstanten, im PR begründet). Ergebnis: Top 3 mit Gründen als Codes (`lessOverhang`, `bigBase`, `stronger`, `lower`).
3. Drehung für „Fläche nach unten“: `geo::turnOntoFace` (gibt es, AP-1.6b3) bzw. Winkel aus der Normale; danach aufs Bett legen (AP-1.6e).
4. Oberfläche: „Druckausrichtung“ im Druckcheck-Panel und als Lösung bei Überhang-Funden; Kärtchen mit Mini-Vorschau (Offscreen-Bild klein) und
   Sätzen („Weniger Überhang: 2 % statt 31 %“, „Stabiler: die Schichten liegen quer zur Last“). Übernehmen = ein Undo-Schritt (Drehung + z).

## Tests
Würfel mit Fase → Fase oben; L-Winkel → auf der langen Seite; Wandhalterung (Ablauf B) → festigkeitsgünstige Lage auf Platz 1 mit Grund `stronger`
(Akzeptanzkriterium); Übernehmen ändert nur `rotX/rotY/rotZ` und `z`.

## Abnahme
So probierst du es aus: Wandhalterung, Druckcheck → „Für mehr Festigkeit auf die Seite legen“ [Ausrichten] → liegt auf der Seite.

## Nicht tun
Keine FEM-Berechnung. Keine automatische Ausrichtung ohne Klick.

## Stand 3.6b (2026-12-03)
- `OrientationController` (Singleton `PrintOrientation`): ein Körper (der gewählte, sonst der erste sichtbare), Hintergrundlauf mit Abbruch, neuer Lauf bei jeder
  Änderung. Zeigt höchstens 3 Vorschläge, die besser als die jetzige Lage sind (Punktzahl > jetzt + 0,05, mindestens ein Grund).
- `DocumentModel::orientBody`: legt die vorgeschlagene Drehung auf die vorhandene (`R · T`), dreht um die Mitte der Körperbox (ADR-0010) und setzt z so, dass der
  tiefste Punkt auf dem Bett liegt; x und y bleiben. Winkel auf 0,01° gerundet. Ein Undo-Schritt („… für den Druck gedreht“). Körper ohne `rotX/rotY/rotZ`
  (Ergebnis von Kombinieren): siehe Stand 3.6d.
- Karte `OrientationCard.qml` (Ansicht ▸ Druckausrichtung, Gruppe Prüfen, Befehlssuche); ohne Dialog. Last: Fläche wählen, „An dieser Fläche hängt eine Last“ (nur die
  Achse zählt, das Vorzeichen nicht).

## Stand 3.6c (2026-12-23)
- **Mini-Vorschau:** `drawOnBedPicture` (in `shape_previews`, reine Software-Zeichnung wie die Formenbilder) zeichnet den Körper in der vorgeschlagenen Lage auf
  einem Stück Druckbett, im Hintergrundlauf der Vorschläge; das Bild kommt als Daten-URL im Vorschlag mit.
- **Lastpfeil** (`LoadArrowLayer.qml`): steht an der gewählten Fläche, solange die Karte offen ist. Klick auf den Pfeil dreht ihn um, das kleine × entfernt ihn.
  Für die Vorschläge zählt nur die Achse. Nur ebene Flächen nehmen eine Last an.
- Die Last hängt am **Namen der Fläche**: Sie dreht sich mit dem Körper mit und verschwindet mit der Fläche. Sie wird nicht gespeichert.
- **Hebelarm:** `loadAt` ist die Stelle der Last. Liegt sie neben dem Schwerpunkt, zählt auch der Arm dorthin als belastet: Auf dem Rücken läge die Last zwar
  in den Schichten, der Arm stünde aber aufrecht und bräche zwischen zwei Schichten. Unter 5 % der Körpergröße zählt der Abstand nicht, ab 10 % voll.
- Akzeptanztest Wandhalterung (L 60 × 40 × 30 mm, 5 mm stark, zwei Senklöcher): Platz 1 liegt auf der Seite, Grund `stronger`.

## Stand 3.6d (2026-12-23)
- **„So hinlegen“ geht bei jedem Körper.** Hat der letzte Schritt keine eigene Drehung (gebohrt, kombiniert, gerundet, frei geformt), kommt ein Schritt `place`
  mit der Drehung dazu, ein Undo-Schritt. Name, Farbe und Flächenfarben gehen mit; alles davor bleibt, wie es ist, und wirkt bei Änderungen weiter.
  Auch ein kombinierter Körper, dessen Teile sich drehen ließen, bekommt diesen Schritt: nur so bleiben die Teile bei späteren Änderungen zueinander richtig.
- Karte und Last folgen dem Körper zum neuen Schritt und beim Rückgängigmachen zurück.
- Löcher vor einem drehenden `place`-Schritt gelten als Teil des Körpers: `reconcileCuts` schneidet sie nicht ein zweites Mal.
- Vorschläge mit gleichen Gründen und gleichen Zahlen erscheinen nur einmal.
- Die Geisterform eines Lochs liegt mit: siehe Stand 3.6e.

## Stand 3.6e (2026-12-23)
- **Löcher liegen mit.** Geisterform, Umriss, Griffe, Maße und Treffer beim Anklicken stehen dort, wo das Loch im gezeigten Körper ist. Das ist nur eine
  Anzeige-Lage (`core::shownPlaceOf`): die Kette der `place`-Schritte hinter dem Schnitt. Dokument und Dateiformat bleiben, wie sie sind.
- Pfeile, Ringe, Eck-Quadrate, Größen-Griffe, Pfeiltasten und Abstandsmaße wirken in der gezeigten Lage; zurückgerechnet wird in die Werte des Loch-Schritts.
  Das rechte Panel zeigt und nimmt weiter diese Werte. Kein Griff musste ausgeblendet werden.
- Schneidet ein Loch mehrere Körper, liegt es in einem, der sich nicht bewegt hat, sonst im ersten. Nach dem Teilen liegt es in dem Teil, der am meisten
  davon enthält. Während eines Zugs wechselt die Anzeige-Lage nicht.
- Ein so gezeigtes Loch **gehört zu seinem Körper** und schneidet keinen anderen: Seine eigene Lage sieht niemand. Zieht man es ganz heraus (oder ist es kein
  Loch mehr), übernimmt sein Schritt beim Loslassen die gezeigte Lage; danach ist es wieder ein gewöhnliches Loch. Alles ein Undo-Schritt.
- „Alles auswählen“ nimmt nur Körper, die zu sehen sind, und greifbare Löcher; was in einem anderen Körper aufgegangen ist, zählt nicht mit.
- Offen: Ein Loch, das den liegenden Körper noch berührt und zugleich in einen zweiten Körper ragt, schneidet den zweiten nicht. Nach „nur Spiegelbild“ steht
  die Geisterform weiter vor der Spiegelung.
