# AP-2.12 Hilfsgeometrie

**Größe:** S · **Phasendatei:** AP-2.12

## Ziel
Hilfsebenen (versetzt, gewinkelt, durch 3 Punkte, tangential an eine Rundung, Mittelebene zwischen zwei Flächen), Hilfsachsen und Hilfspunkte,
um dort zu skizzieren, zu teilen oder zu spiegeln. Dezent dargestellt, im Rezept als Schritt sichtbar, ein- und ausblendbar, nie gedruckt
oder exportiert.

## Voraussetzungen
AP-2.1 (Skizzen brauchen Ebenen), AP-2.10 (Hilfsebenen beziehen sich auf Flächen).

## Vorher lesen
`docs/02-ux-konzept.md` §12 (Hilfsebene/Helper Plane), AP-2.1-Anleitung (`SketchPlane`), `docs/adr/0003`.

## Haltepunkte
1. **Darstellung:** Empfehlung: halbtransparentes Rechteck mit gestricheltem Rand (Größe passend zum bezogenen Körper, Griffe an den Ecken
   nur zur Darstellung), Achsen als gestrichelte Linie, Punkte als kleines Kreuz. Mockup/Bild vorher.

## Schritte
1. Feature-Typen `helperPlane` (Wort `mode`: offset | angle | threePoints | tangent | midPlane; Werte je Modus: `offset` mm, `angle` Grad;
   `refs`: Fläche(n)/Kante/Punkte), `helperAxis` (durch 2 Punkte, Kante, Zylinderachse), `helperPoint` (Ecke, Mitte, Koordinaten).
   `newBodies = 0`; Ergebnis ist eine **Bezugsgeometrie** (neue Ergebnis-Art `RecomputeResult::datums`, Ebene = Ursprung + Normale +
   u-Achse). Namen `F9/helperPlane/plane`.
2. Rechnungen rein in der GAL (`geo/datum.h`): Ebene aus 3 Punkten, Mittelebene aus zwei parallelen Ebenen (nicht parallel → Fehler
   `datumNotParallel`), Tangentialebene an Zylinder in einem Winkel, gewinkelte Ebene um eine Kante. Tests je Fall mit Zahlen.
3. Oberfläche: Werkzeuggruppe (nach Mockup), Hinweiszeile führt durch die Klicks („Klicke die Fläche, von der aus versetzt wird“), Griff für
   Abstand/Winkel (Pfeil bzw. Ring wie Gizmo), Tippen ersetzt Ziehen. Regel 10.
4. Skizze (AP-2.1) und Teilen (AP-1.7e) akzeptieren eine Hilfsebene als Ebene. Spiegeln (AP-2.8) ebenso.
5. Rezept: Schritt mit eigenem Symbol; Auge blendet aus (Ausblenden der **Anzeige**, nicht `suppressed` – Haltepunkt, falls unklar: Empfehlung
   eigene Sichtbarkeit wie bei Körpern).
6. Export/Druckcheck ignorieren Bezugsgeometrie (Test).

## Stand und Festlegungen (AP-2.12c, Hilfsebene nutzen)
Umgesetzt: Skizze, Teilen und Spiegeln liegen auf einer Hilfsebene; Pfeil für den Abstand am gewählten Hilfsebenen-Schritt.
Festlegungen:
- **Verweis statt Koordinaten:** `refs["datum"]` mit `F<n>/helperPlane/plane` (`core/datum_ref.h`). Die Neuberechnung gibt dem
  Schritt die gerade berechnete Ebene (`ExecuteInput::datum`); sie geht in den Cache-Schlüssel ein. Bisherige Wörter und Werte des
  Schritts (Grundebene, Achse, Spiegelebene) bleiben gespeichert, wirken dann aber nicht.
- **Nie eine andere Ebene:** Hilfsebene gelöscht oder ausgeschaltet → „braucht Hilfe“ (Warnung, letztes gültiges Ergebnis);
  Hilfsebene mit Fehler → der Folgeschritt meldet den Fehler des früheren Schritts. Eine gleich aussehende Ebene wird nie
  stillschweigend genommen. Reihenfolge und Löschrückfrage kennen die Abhängigkeit.
- **Teilen:** Teil A liegt hinter der Ebene, Teil B davor (Seite der Normalen); Schnittflächen `cutA`/`cutB`. Verfehlt die Ebene den
  Körper, ist das ein Fehler mit Hinweis. **Spiegeln:** Ursprung und Normale der Hilfsebene.
- **Wählen:** Beim Skizzenstart ist die gezeichnete Fläche (80 × 80 mm) anklickbar; ein Körper davor hat Vorrang. Ausgeblendete
  Hilfsebenen sind nicht anklickbar. Bei Teilen und Spiegeln wählt das Eigenschaftenfeld (Abschnitt „Ebene“: Achse oder eine
  frühere Hilfsebene, ein Undo-Schritt); beim Anlegen gilt weiterhin die Achse.
- Es gibt bisher nur den Modus „versetzt“, daher nur den Pfeil und keinen Bogen für einen Winkel.

## Stand und Festlegungen (AP-2.12d, weitere Ebenen-Arten)
Umgesetzt: Modi `angle`, `threePoints` und `midPlane` im Schritt `helperPlane` (Worte in `mode`, Zahlen `angle` und `p1x` bis `p3z`, zweite Fläche in `refs["plane2"]`), Knöpfe „Versatz / Winkel / Drei Punkte“ im Feld rechts, Befehl „Ebene zwischen zwei Flächen“ (zwei Flächen eines Körpers wählen).
Festlegungen:
- **Gewinkelt:** dreht um die erste Achse (u) der Ausgangsebene durch deren Ursprung (bei einer Fläche: Richtung ihrer längsten Kante, durch ihre Mitte), nicht um eine frei gewählte Kante.
- **3 Punkte:** neun Zahlen (Koordinaten, tippbar, Ausdrücke erlaubt); Punkte auf einer Linie → Fehler `datumDegenerate`. Punkte aus Ecken des Körpers folgen später mit Vertex-Verweisen.
- **Mittelebene:** zwei ebene Flächen desselben Körpers; nicht parallel → Fehler `datumNotParallel`, nie eine falsche Ebene. Sie wandert mit den Flächen (Naming-Test: Quader höher → Ebene höher).
- Der Pfeil-Griff gilt nur im Modus „versetzt“; ein Bogen für den Winkel kommt später.

## Stand und Festlegungen (AP-2.12d, Tangentialebene, Hilfsachsen, Hilfspunkte)
- **Tangentialebene** (`mode` = `tangent`): berührt eine runde Fläche; `angle` zählt rund um die Achse von der x-Richtung des Modells (bei Achse längs x von y), rechtshändig. Kernel: `roundFace`. „Hilfsebene“ auf einer runden Fläche legt sie an.
- **Hilfsachse** (`helperAxis`, Verweis `refs["face"]`): `twoPoints` (sechs Zahlen), `round` (Achse einer runden Fläche), `faceNormal` (durch die Mitte einer ebenen Fläche, quer dazu). **Hilfspunkt** (`helperPoint`): `coordinates` oder `faceCentre`.
- Ergebnis wie bei der Hilfsebene ein Rahmen ohne Elemente (`FeatureResult::sketch->plane`): Punkt = Ursprung, Achse = Linie durch den Ursprung längs der ersten Achse. Gezeichnet als Linie (±40 mm) bzw. Kreuz, ausblendbar (`shown`), nie exportiert.

Offen:
- Achsen und Punkte als Bezug für Skizze, Teilen, Spiegeln und Muster (bisher nur Ebenen); Punkte aus Ecken und Achsen aus Kanten (braucht Kanten-Abfragen); Bogen-Griff für „gewinkelt“.
- Hilfsachsen und Hilfspunkte (zurückgestellt).
- Hilfsebene schon beim Anlegen von Teilen/Spiegeln wählen (Klick in der Ansicht), Spiegeln an einer Körperfläche.
- Fläche in Größe des bezogenen Körpers, gestrichelter Rand.

## Tests
Golden für jede Ebenenart (Normale, Ursprung); Verweis bleibt nach Maßänderung am Körper (Naming-Szenario, AP-2.10-Suite ergänzen); Undo.

## Abnahme
So probierst du es aus: Quader, Hilfsebene „versetzt“ 10 mm von der Oberseite → Ebene schwebt darüber; Skizze darauf. Quader höher → Ebene
wandert mit.

## Nicht tun
Keine Hilfsgeometrie im Export. Keine Hilfskörper.
